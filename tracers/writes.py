#!/usr/bin/env python3
# SPDX-License-Identifier: Unlicense
# Traces the stores a function makes into its output buffers, under QEMU (mps2-an386), and
# warns about
#   - a byte of an output buffer that is written more than once (the one-time-write check);
#   - a stored byte value that is not the final value at that address (the value check), and
#     whether it is at least a bitwise subset of the final byte (a byte built by two stores).
# Warnings only: it fails nothing, and for compiled C the stores are the compiler's.
#
# How: QEMU runs the test binary with its gdb stub; this script speaks the gdb remote protocol
# itself (no gdb needed). It breaks at the function's entry, takes each buffer's address from
# an argument register and sets a write watchpoint on the buffer. The stub stops before each
# store and names its address; the script decodes the store instruction for its size, steps
# it, and reads the bytes it wrote. At the function's return it reads the final content and
# checks it against its own copy (the self-check: a store it missed shows there).
#
# Usage (repo root):
#   python3 tracers/writes.py <elf> <function> <name>=<reg>:<len>...
#       [--calls N] [--port P] [--top K] [--max-stops N]
#   e.g. ... elf/crypto_sign_ml-dsa-44_m4fstack_test.elf crypto_sign_ctx sig=r0:2420
#   <len> may be @r1-32: the 32-bit value the function leaves at the pointer in r1, minus 32
#   (a signature's length from *smlen and the test's 32-byte message), from a first run.
# Starts and ends its own qemu-system-arm; writes nothing but its standard output.
import argparse, collections, os, shutil, socket, struct, subprocess, sys, time


def elf_symbols(path):
    """Function symbols of an ELF32 little-endian file: sorted [(addr, size, name)]."""
    d = open(path, "rb").read()
    assert d[:6] == b"\x7fELF\x01\x01", "not an ELF32 little-endian file"
    shoff, = struct.unpack_from("<I", d, 0x20)
    shentsize, shnum = struct.unpack_from("<HH", d, 0x2E)
    secs = [struct.unpack_from("<10I", d, shoff + i * shentsize) for i in range(shnum)]
    out = []
    for s in secs:
        if s[1] != 2:  # SHT_SYMTAB
            continue
        stroff = secs[s[6]][4]
        for o in range(s[4], s[4] + s[5], 16):
            name, value, size, info, _, _ = struct.unpack_from("<IIIBBH", d, o)
            if info & 0xF == 2:  # STT_FUNC
                end = d.index(b"\0", stroff + name)
                out.append((value & ~1, size, d[stroff + name:end].decode()))
    return sorted(set(out))


def store(h1, h2, r):
    """(address, bytes) written by the Thumb store instruction with halfwords h1, h2 and the
    registers r before it runs; None if the instruction is not a store this decoder knows."""
    pop = lambda x: bin(x).count("1")
    M = 0xFFFFFFFF
    if h1 < 0xE800:  # 16-bit encodings
        rn, rm, imm5 = r[(h1 >> 3) & 7], r[(h1 >> 6) & 7], (h1 >> 6) & 31
        if h1 & 0xFE00 == 0x5000:
            return (rn + rm) & M, 4  # STR [Rn, Rm]
        if h1 & 0xFE00 == 0x5200:
            return (rn + rm) & M, 2  # STRH [Rn, Rm]
        if h1 & 0xFE00 == 0x5400:
            return (rn + rm) & M, 1  # STRB [Rn, Rm]
        if h1 & 0xF800 == 0x6000:
            return (rn + 4 * imm5) & M, 4  # STR [Rn, #imm]
        if h1 & 0xF800 == 0x7000:
            return (rn + imm5) & M, 1  # STRB [Rn, #imm]
        if h1 & 0xF800 == 0x8000:
            return (rn + 2 * imm5) & M, 2  # STRH [Rn, #imm]
        if h1 & 0xF800 == 0x9000:
            return (r[13] + 4 * (h1 & 0xFF)) & M, 4  # STR [SP, #imm]
        if h1 & 0xFE00 == 0xB400:
            k = 4 * pop(h1 & 0x1FF)
            return (r[13] - k) & M, k  # PUSH
        if h1 & 0xF800 == 0xC000:
            return r[(h1 >> 8) & 7], 4 * pop(h1 & 0xFF)  # STMIA
        return None
    rn = r[h1 & 0xF]
    if h1 & 0xFF10 == 0xF800 and (h1 >> 5) & 3 < 3:  # STRB, STRH, STR
        size = 1 << ((h1 >> 5) & 3)
        if h1 & 0x80:
            return (rn + (h2 & 0xFFF)) & M, size  # [Rn, #imm12]
        if h2 & 0x800:
            off = (h2 & 0xFF) if h2 & 0x200 else -(h2 & 0xFF)
            return (rn + off if h2 & 0x400 else rn) & M, size  # imm8, pre- or post-indexed
        if h2 & 0xFC0 == 0:
            return (rn + (r[h2 & 0xF] << ((h2 >> 4) & 3))) & M, size  # [Rn, Rm, LSL #n]
        return None
    if h1 & 0xFE50 == 0xE840 and h1 & 0x0120:  # STRD
        off = 4 * (h2 & 0xFF) if h1 & 0x80 else -4 * (h2 & 0xFF)
        return (rn + off if h1 & 0x100 else rn) & M, 8
    if h1 & 0xFE50 == 0xE800 and (h1 >> 7) & 3 in (1, 2):  # STM, STMDB, PUSH
        k = 4 * pop(h2 & 0x5FFF)
        return (rn if (h1 >> 7) & 3 == 1 else rn - k) & M, k
    if h2 & 0x0E00 == 0x0A00:
        if h1 & 0xFF30 == 0xED00:  # VSTR
            off = 4 * (h2 & 0xFF) if h1 & 0x80 else -4 * (h2 & 0xFF)
            return (rn + off) & M, 8 if h2 & 0x100 else 4
        if h1 & 0xFE10 == 0xEC00:  # VSTM, VPUSH
            k = 4 * (h2 & 0xFF)
            return (rn - k if h1 & 0x100 else rn) & M, k
    return None


class Rsp:
    """A minimal client of the gdb remote serial protocol."""

    def __init__(self, port, timeout=600):
        for _ in range(100):
            try:
                self.s = socket.create_connection(("127.0.0.1", port))
                break
            except OSError:
                time.sleep(0.05)
        else:
            sys.exit("no connection to the gdb stub")
        self.s.settimeout(timeout)
        self.s.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
        self.buf = bytearray()

    def _byte(self):
        if not self.buf:
            chunk = self.s.recv(65536)
            if not chunk:
                sys.exit("the gdb stub closed the connection")
            self.buf.extend(chunk)
        b = self.buf[0]
        del self.buf[0]
        return b

    def cmd(self, data):
        self.s.sendall(b"$" + data + b"#" + b"%02x" % (sum(data) & 0xFF))
        while self._byte() != ord("$"):
            pass
        raw = bytearray()
        while True:
            b = self._byte()
            if b == ord("#"):
                break
            raw.append(b)
        self._byte(), self._byte()
        self.s.sendall(b"+")
        out, i = bytearray(), 0
        while i < len(raw):  # run-length decoding
            if raw[i] == ord("*"):
                out.extend(bytes([out[-1]]) * (raw[i + 1] - 29))
                i += 2
            else:
                out.append(raw[i])
                i += 1
        return bytes(out)

    def ok(self, data):
        r = self.cmd(data)
        if r != b"OK":
            sys.exit(f"{data.decode()}: the stub answered {r!r}")

    def regs(self):
        r = self.cmd(b"g")
        return [int.from_bytes(bytes.fromhex(r[i * 8:i * 8 + 8].decode()), "little")
                for i in range(16)]

    def mem(self, addr, n):
        out = bytearray()
        while len(out) < n:
            k = min(1024, n - len(out))
            r = self.cmd(b"m%x,%x" % (addr + len(out), k))
            if r[:1] == b"E" and len(r) == 3:
                sys.exit(f"memory read at {addr + len(out):#x}: {r!r}")
            out.extend(bytes.fromhex(r.decode()))
        return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("elf")
    ap.add_argument("function")
    ap.add_argument("regions", nargs="+", help="<name>=<reg>:<len>, e.g. sig=r0:2420")
    ap.add_argument("--calls", type=int, default=1)
    ap.add_argument("--port", type=int, default=47123)
    ap.add_argument("--top", type=int, default=8)
    ap.add_argument("--max-stops", type=int, default=0, help="end a call's trace early")
    a = ap.parse_args()

    syms = elf_symbols(a.elf)
    entry = [s for s in syms if s[2] == a.function]
    if not entry:
        sys.exit(f"{a.elf}: no function symbol {a.function}")
    func = entry[0][0]

    def start():
        return subprocess.Popen(
            ["qemu-system-arm", "-M", "mps2-an386", "-nographic", "-semihosting", "-kernel",
             a.elf, "-S", "-gdb", f"tcp:127.0.0.1:{a.port}"],
            stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)

    def probe(reg, minus):
        """The 32-bit value the function leaves at the pointer in <reg>, minus <minus>: a first
        run of the same binary, whose randombytes is not random, so the traced run repeats it."""
        q = start()
        try:
            p = Rsp(a.port)
            p.cmd(b"?")
            p.ok(b"Z1,%x,2" % func)
            p.cmd(b"c")
            r = p.regs()
            p.ok(b"z1,%x,2" % func)
            p.ok(b"Z1,%x,2" % (r[14] & ~1))
            p.cmd(b"c")
            return int.from_bytes(p.mem(r[reg], 4), "little") - minus
        finally:
            q.kill()
            q.wait()
            time.sleep(0.2)

    specs = []
    for r in a.regions:
        name, rest = r.split("=")
        reg, length = rest.split(":")
        if length[0] == "@":
            preg, minus = length[1:].split("-")
            length = probe(int(preg[1:]), int(minus))
            if not 0 < length < 1 << 20:
                sys.exit(f"{name}: probed length {length}")
        specs.append((name, int(reg[1:]), int(length)))

    def where(pc):
        best = None
        for addr, size, name in syms:
            if addr <= pc:
                best = (addr, name)
            else:
                break
        return f"{best[1]}+{pc - best[0]:#x}" if best else "?"

    def lines(pcs):
        tool = shutil.which("arm-none-eabi-addr2line")
        if not tool or not pcs:
            return {}
        out = subprocess.run([tool, "-e", a.elf] + [hex(p) for p in pcs],
                             capture_output=True, text=True).stdout.splitlines()
        return {p: os.path.relpath(l.split(" ")[0]) if l[:1] == "/" else l
                for p, l in zip(pcs, out)}

    def table(title, stores, top):
        """Stores [(pc, offset)] grouped by program counter, most frequent first."""
        by = collections.defaultdict(list)
        for pc, off in stores:
            by[pc].append(off)
        ln = lines(sorted(by))
        print(f"    {title}:")
        for pc, offs in sorted(by.items(), key=lambda kv: -len(kv[1]))[:top]:
            print(f"    {len(offs):6d} at {pc:#x} {where(pc)} {ln.get(pc, '')}: "
                  f"offsets {min(offs)}..{max(offs)}")
        if len(by) > top:
            print(f"    ... {len(by) - top} more program counters")

    def funcs(stores):
        c = collections.Counter(where(pc).split("+")[0] for pc, _ in stores)
        return ",".join(f"{k}:{v}" for k, v in c.most_common(5)) or "-"

    version = subprocess.run(["qemu-system-arm", "--version"], capture_output=True,
                             text=True).stdout.splitlines()[0]
    print(f"{a.elf}, {a.function}, {version}")
    qemu = start()
    try:
        g = Rsp(a.port)
        g.cmd(b"?")
        for call in range(1, a.calls + 1):
            g.ok(b"Z1,%x,2" % func)
            g.cmd(b"c")
            r = g.regs()
            if r[15] & ~1 != func:
                sys.exit(f"call {call}: stopped at {r[15]:#x}, not at {a.function}")
            g.ok(b"z1,%x,2" % func)
            ret = r[14] & ~1
            g.ok(b"Z1,%x,2" % ret)
            regions = [(name, r[reg], length) for name, reg, length in specs]
            shadow = {name: g.mem(base, n) for name, base, n in regions}
            # per region: every byte store in order, (pc, offset, value stored)
            events = {name: [] for name, _, _ in regions}
            unknown = collections.Counter()  # store instructions the decoder does not know

            def watch(on):
                for _, base, n in regions:
                    g.ok((b"Z2,%x,%x" if on else b"z2,%x,%x") % (base, n))

            watch(True)
            stops = 0
            print(f"  .. call {call}: entered {a.function}, returns to {ret:#x}, "
                  + ", ".join(f"{n} at {b:#x}" for n, b, _ in regions),
                  file=sys.stderr, flush=True)
            t0 = time.time()
            while True:
                g.cmd(b"c")
                r = g.regs()
                pc = r[15] & ~1
                if pc == ret:
                    break
                stops += 1
                if stops % 2000 == 0:
                    print(f"  .. call {call}: stop {stops} at {pc:#x} {where(pc)}, "
                          f"{time.time() - t0:.0f} s", file=sys.stderr, flush=True)
                if a.max_stops and stops > a.max_stops:
                    print(f"  stopped early after {a.max_stops} stops (--max-stops)")
                    break
                # the stub's stop reply names the watchpoint, not the store's address, so the
                # address and the size are decoded from the instruction and the registers
                h1, h2 = struct.unpack("<HH", g.mem(pc, 4))
                size = store(h1, h2, r)
                watch(False)  # with the watchpoint set, a step stops at the same store again
                g.cmd(b"s")
                watch(True)
                for name, base, n in regions:
                    if size is not None:
                        lo, hi = max(size[0], base), min(size[0] + size[1], base + n)
                        if lo < hi:
                            now = g.mem(lo, hi - lo)
                            for j in range(hi - lo):
                                events[name].append((pc, lo - base + j, now[j]))
                            shadow[name][lo - base:hi - base] = now
                    else:  # unknown store: only its changes of value are seen
                        now = g.mem(base, n)
                        old = shadow[name]
                        for off in range(n):
                            if now[off] != old[off]:
                                events[name].append((pc, off, now[off]))
                        shadow[name] = now
                if size is None:
                    unknown[(pc, h1, h2)] += 1
                if g.regs()[15] & ~1 == ret:
                    break
            watch(False)
            g.ok(b"z1,%x,2" % ret)

            print(f"== call {call} of {a.function}: {stops} store instructions into the "
                  f"buffers, {time.time() - t0:.0f} s")
            for (pc, h1, h2), c in unknown.most_common(5):
                print(f"  WARNING: store instruction {h1:04x} {h2:04x} at {pc:#x} {where(pc)} is "
                      f"not decoded ({c} stops): only its changes of value are counted")
            for name, base, n in regions:
                final = g.mem(base, n)
                check = "passed" if final == shadow[name] else "FAILED"
                ev = events[name]
                count = collections.Counter(off for _, off, _ in ev)
                seen = set()
                rewrites = []  # stores to a byte already written in this call
                for pc, off, _ in ev:
                    if off in seen:
                        rewrites.append((pc, off))
                    seen.add(off)
                multi = [off for off, c in count.items() if c > 1]
                bad = [(pc, off) for pc, off, v in ev if v != final[off]]
                notsub = [(pc, off) for pc, off, v in ev if v & ~final[off]]
                # bytes written more than once whose every store is a subset of the final byte
                dirty = set(off for _, off in notsub)
                packer = [off for off in multi if off not in dirty]
                print(f"  {name} at {base:#x}, {n} bytes, self-check {check}: {len(ev)} byte stores; "
                      f"{n - len(count)} bytes never written, "
                      f"{len(count) - len(multi)} written once, {len(multi)} written more than "
                      f"once (at most {max(count.values(), default=0)} times)")
                if multi:
                    print(f"  WARNING: {name}: {len(multi)} bytes written more than once; "
                          f"{len(packer)} of them only ever held bits of the final byte, "
                          f"{len(multi) - len(packer)} held another value")
                    table("stores to a byte already written", rewrites, a.top)
                if notsub:
                    print(f"  WARNING: {name}: {len(notsub)} stores of a value that is not a "
                          f"bitwise subset of the final byte, at {len(dirty)} offsets "
                          f"({len(bad)} stores of a value that is not final)")
                    table("stores of a value that is not a subset of the final byte", notsub, a.top)
                print("\t".join(map(str, [
                    "RESULT", call, name, n, check, len(ev), n - len(count),
                    len(count) - len(multi), len(multi), max(count.values(), default=0),
                    len(packer), len(bad), len(notsub), len(dirty),
                    sum(unknown.values()), funcs(rewrites), funcs(notsub)])))
    finally:
        qemu.kill()
        qemu.wait()


if __name__ == "__main__":
    main()

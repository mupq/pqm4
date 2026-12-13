#!/usr/bin/env python3
# SPDX-License-Identifier: Unlicense
# Traces the stores a function makes into its output buffers, under an emulator, and
# warns about
#   - a byte of an output buffer that is written more than once (the one-time-write check);
#   - a stored byte value that is not the final value at that address (the value check), and
#     whether it is at least a bitwise subset of the final byte (a byte built by two stores).
# Warnings only: it fails nothing, and for compiled C the stores are the compiler's.
#
# How: the emulator runs the test binary with its gdb stub; this script speaks the gdb remote
# protocol itself (no gdb needed). It breaks at the function's entry, takes each buffer's address from
# an argument register and sets a write watchpoint on the buffer. The stub stops before each
# store; the instruction set decodes the store for its address and size, the script steps
# it, and reads the bytes it wrote. At the function's return it reads the final content and
# checks it against its own copy (the self-check: a store it missed shows there).
#
# Usage (repo root):
#   python3 tracers/writes.py <elf> <function> <name>=<reg>:<len>...
#       [--calls N] [--isa NAME] [--port P] [--top K] [--max-stops N]
#   e.g. ... elf/crypto_sign_ml-dsa-44_m4fstack_test.elf crypto_sign_ctx sig=r0:2420
#   <len> may be @r1-32: the 32-bit value the function leaves at the pointer in r1, minus 32
#   (a signature's length from *smlen and the test's 32-byte message), from a first run.
# --isa names the instruction set, a module of tracers/isa/ (default armv7m); it brings the
#   emulator, the registers and the decoding of a store.
# Starts and ends its own emulator; writes nothing but its standard output.
import argparse, collections, os, sys, time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import gdbstub  # noqa: E402
import isa as isas  # noqa: E402
from gdbstub import elf_symbols  # noqa: E402,F401  (sweep.py imports it from here)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("elf")
    ap.add_argument("function")
    ap.add_argument("regions", nargs="+", help="<name>=<reg>:<len>, e.g. sig=r0:2420")
    ap.add_argument("--calls", type=int, default=1)
    ap.add_argument("--isa", default=isas.DEFAULT)
    ap.add_argument("--port", type=int, default=47123)
    ap.add_argument("--top", type=int, default=8)
    ap.add_argument("--max-stops", type=int, default=0, help="end a call's trace early")
    a = ap.parse_args()
    isa = isas.load(a.isa)

    sym = gdbstub.Symbols(a.elf, isa)
    if a.function not in sym.addr:
        sys.exit(f"{a.elf}: no function symbol {a.function}")
    func = sym.addr[a.function]
    where, lines = sym.at, sym.lines

    def start():
        return gdbstub.start(isa, a.elf, a.port)

    def probe(reg, minus):
        """The word the function leaves at the pointer in <reg>, minus <minus>: a first
        run of the same binary, whose randombytes is not random, so the traced run repeats it."""
        q = start()
        try:
            p = gdbstub.Rsp(a.port)
            p.cmd(b"?")
            p.breakpoint(isa, func)
            p.cmd(b"c")
            r = isa.regs(p)
            p.breakpoint(isa, func, False)
            p.breakpoint(isa, isa.return_address(r))
            p.cmd(b"c")
            return int.from_bytes(p.mem(isa.reg(r, reg), isa.word), "little") - minus
        finally:
            gdbstub.stop(q)

    specs = []
    for r in a.regions:
        name, rest = r.split("=")
        reg, length = rest.split(":")
        if length[0] == "@":
            preg, minus = length[1:].split("-")
            length = probe(preg, int(minus))
            if not 0 < length < 1 << 20:
                sys.exit(f"{name}: probed length {length}")
        specs.append((name, reg, int(length)))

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

    print(f"{a.elf}, {a.function}, {gdbstub.emulator_version(isa)}")
    qemu = start()
    try:
        g = gdbstub.Rsp(a.port)
        g.cmd(b"?")
        for call in range(1, a.calls + 1):
            g.breakpoint(isa, func)
            g.cmd(b"c")
            r = isa.regs(g)
            if isa.pc(r) != func:
                sys.exit(f"call {call}: stopped at {isa.pc(r):#x}, not at {a.function}")
            g.breakpoint(isa, func, False)
            ret = isa.return_address(r)
            g.breakpoint(isa, ret)
            regions = [(name, isa.reg(r, reg), length) for name, reg, length in specs]
            shadow = {name: g.mem(base, n) for name, base, n in regions}
            # per region: every byte store in order, (pc, offset, value stored)
            events = {name: [] for name, _, _ in regions}
            unknown = collections.Counter()  # store instructions the decoder does not know

            def watch(on):
                for _, base, n in regions:
                    g.watch(base, n, on)

            watch(True)
            stops = 0
            print(f"  .. call {call}: entered {a.function}, returns to {ret:#x}, "
                  + ", ".join(f"{n} at {b:#x}" for n, b, _ in regions),
                  file=sys.stderr, flush=True)
            t0 = time.time()
            while True:
                g.cmd(b"c")
                r = isa.regs(g)
                pc = isa.pc(r)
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
                code = bytes(g.mem(pc, isa.code_bytes))
                size = isa.store_at(code, r)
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
                    unknown[(pc, code.hex())] += 1
                if isa.pc(isa.regs(g)) == ret:
                    break
            watch(False)
            g.breakpoint(isa, ret, False)

            print(f"== call {call} of {a.function}: {stops} store instructions into the "
                  f"buffers, {time.time() - t0:.0f} s")
            for (pc, code), c in unknown.most_common(5):
                print(f"  WARNING: store instruction {code} at {pc:#x} {where(pc)} is "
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
        gdbstub.stop(qemu)


if __name__ == "__main__":
    main()

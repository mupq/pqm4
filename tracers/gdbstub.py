# SPDX-License-Identifier: Unlicense
# What the tracers share and no instruction set owns: the ELF symbol table, a client of the
# gdb remote serial protocol, and the start of the emulator.
import os, shutil, socket, struct, subprocess, sys, time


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
                out.append((value, size, d[stroff + name:end].decode()))
    return out


class Symbols:
    """The function symbols of a binary, with the addresses an instruction set gives them."""

    def __init__(self, elf, isa):
        self.elf, self.isa = elf, isa
        self.syms = sorted(set((isa.code_address(v), size, name)
                               for v, size, name in elf_symbols(elf)))
        self.addr = {name: ad for ad, _, name in self.syms}

    def where(self, pc):
        """(function, offset) of a program counter."""
        best = None
        for ad, _, name in self.syms:
            if ad <= pc:
                best = (ad, name)
            else:
                break
        return (best[1], pc - best[0]) if best else ("?", 0)

    def at(self, pc):
        name, off = self.where(pc)
        return f"{name}+{off:#x}"

    def lines(self, pcs):
        """Source file and line of each program counter, where the toolchain's addr2line is found."""
        tool = shutil.which(self.isa.addr2line)
        if not tool or not pcs:
            return {}
        out = subprocess.run([tool, "-e", self.elf] + [hex(p) for p in pcs],
                             capture_output=True, text=True).stdout.splitlines()
        return {p: os.path.relpath(l.split(" ")[0]) if l[:1] == "/" else l
                for p, l in zip(pcs, out)}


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

    def mem(self, addr, n):
        out = bytearray()
        while len(out) < n:
            k = min(1024, n - len(out))
            r = self.cmd(b"m%x,%x" % (addr + len(out), k))
            if r[:1] == b"E" and len(r) == 3:
                sys.exit(f"memory read at {addr + len(out):#x}: {r!r}")
            out.extend(bytes.fromhex(r.decode()))
        return out

    def breakpoint(self, isa, addr, on=True):
        self.ok((b"Z" if on else b"z") + b"1,%x,%x" % (addr, isa.breakpoint_kind))

    def watch(self, addr, n, on=True):
        self.ok((b"Z" if on else b"z") + b"2,%x,%x" % (addr, n))


def start(isa, elf, port):
    """The emulator of an instruction set's platform, stopped at reset, its gdb stub on port."""
    return subprocess.Popen(
        isa.emulator + ["-kernel", elf, "-S", "-gdb", f"tcp:127.0.0.1:{port}"],
        stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)


def stop(process):
    process.kill()
    process.wait()
    time.sleep(0.2)


def emulator_version(isa):
    return subprocess.run([isa.emulator[0], "--version"], capture_output=True,
                          text=True).stdout.splitlines()[0]

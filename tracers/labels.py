#!/usr/bin/env python3
# SPDX-License-Identifier: Unlicense
# Follows secrecy labels through one call of an implementation under QEMU (mps2-an386) and
# reports every store of classified data into an output declared public, and every store
# of an intermediate secret into any declared output.
#
# Usage (repo root):
#   python3 tracers/labels.py <implementation dir> [--function NAME] [--calls N]
#       [--no-declassify] [--no-lower] [--port P]
#   e.g. python3 tracers/labels.py crypto_sign/ml-dsa-44/m4fstack
# Labels are the five macros of common/crypto_declassify.h. The traced function is the one
# that makes the first label call, unless --function names it.
# --no-declassify is a control run: declassify labels are ignored, so everything derived from
#   classified data is reported.
# --no-lower is the control run for intermediate secrets: crypto_classify does not lower
#   an intermediate secret, so everything derived from one is reported in every output.
#
# How: it builds the test binary with PQM4_TRACE_LABELS (then rebuilds the normal one), runs
# it under QEMU's gdb stub, and single-steps the traced call. Before each step it reads the
# registers, disassembles the instruction (capstone) and moves the labels:
#   - one label per register and per byte of memory: none, classified, or intermediate
#     secret (abs_classify); a result takes the strictest label of its inputs;
#   - every register an instruction writes takes the label of every register and memory byte
#     it reads; a store gives the stored bytes the label of the stored registers;
#   - address registers pass no label on; the flags are one register, read by every
#     instruction in an IT block; branches are not followed.
# It needs the capstone Python package and arm-none-eabi-addr2line (optional, for lines).
# Stepping is slow: expect ten thousand instructions per second.
import argparse, collections, os, shutil, struct, subprocess, sys, time

from capstone import Cs, CS_ARCH_ARM, CS_MODE_THUMB, CS_MODE_MCLASS, CS_AC_READ, CS_AC_WRITE
from capstone import arm as A

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from writes import Rsp, elf_symbols  # noqa: E402

FLAGS, S0, NREG = 16, 17, 49
CLASSIFIED, ABS = 1, 3  # labels; the bitwise OR of two is the stricter one
MARKERS = ["crypto_label_classify", "crypto_label_declassify", "crypto_label_public_output",
           "crypto_label_secret_output", "crypto_label_abs_classify"]
KINDS = ["classify", "declassify", "public_output", "secret_output", "abs_classify"]

LOAD = {A.ARM_INS_LDR: 4, A.ARM_INS_LDRB: 1, A.ARM_INS_LDRH: 2, A.ARM_INS_LDRSB: 1,
        A.ARM_INS_LDRSH: 2, A.ARM_INS_VLDR: 0}
STORE = {A.ARM_INS_STR: 4, A.ARM_INS_STRB: 1, A.ARM_INS_STRH: 2, A.ARM_INS_VSTR: 0}
SIGNED = {A.ARM_INS_LDRSB, A.ARM_INS_LDRSH}
# multi-register instructions: (first list operand, is a load, where the block starts)
MULTI = {A.ARM_INS_PUSH: (0, False, "sp-"), A.ARM_INS_POP: (0, True, "sp"),
         A.ARM_INS_VPUSH: (0, False, "sp-"), A.ARM_INS_VPOP: (0, True, "sp"),
         A.ARM_INS_LDM: (1, True, "base"), A.ARM_INS_LDMDB: (1, True, "base-"),
         A.ARM_INS_STM: (1, False, "base"), A.ARM_INS_STMDB: (1, False, "base-"),
         A.ARM_INS_VLDMIA: (1, True, "base"), A.ARM_INS_VLDMDB: (1, True, "base-"),
         A.ARM_INS_VSTMIA: (1, False, "base"), A.ARM_INS_VSTMDB: (1, False, "base-"),
         A.ARM_INS_LDRD: (0, True, "mem"), A.ARM_INS_STRD: (0, False, "mem")}
NO_LABEL_EFFECT = {A.ARM_INS_IT, A.ARM_INS_NOP, A.ARM_INS_TBB, A.ARM_INS_TBH, A.ARM_INS_PLD}
COMPARE = {A.ARM_INS_CMP, A.ARM_INS_CMN, A.ARM_INS_TST}
CARRY_IN = {A.ARM_INS_ADC, A.ARM_INS_SBC, A.ARM_INS_RRX}


def label_idx(reg):
    """Label indices of a capstone register; () for the program counter and the rest."""
    if A.ARM_REG_R0 <= reg <= A.ARM_REG_R12:
        return (reg - A.ARM_REG_R0,)
    if reg == A.ARM_REG_SP:
        return (13,)
    if reg == A.ARM_REG_LR:
        return (14,)
    if reg in (A.ARM_REG_CPSR, A.ARM_REG_APSR, A.ARM_REG_APSR_NZCV):
        return (FLAGS,)
    if A.ARM_REG_S0 <= reg <= A.ARM_REG_S31:
        return (S0 + reg - A.ARM_REG_S0,)
    if A.ARM_REG_D0 <= reg <= A.ARM_REG_D15:
        k = S0 + 2 * (reg - A.ARM_REG_D0)
        return (k, k + 1)
    return ()


def value_idx(reg):
    """Index of a core register in the register dump; None if it is not one."""
    if A.ARM_REG_R0 <= reg <= A.ARM_REG_R12:
        return reg - A.ARM_REG_R0
    return {A.ARM_REG_SP: 13, A.ARM_REG_LR: 14, A.ARM_REG_PC: 15}.get(reg)


class Insn:
    __slots__ = ("pc", "size", "text", "skip", "src", "dst", "sets_flags", "compare", "mem",
                 "load", "store", "signed", "multi", "check_reg", "unmodeled")


def decode(md, pc, code):
    """The label-relevant content of the instruction at pc."""
    d = Insn()
    d.pc, d.skip, d.src, d.dst, d.mem, d.multi = pc, False, [], [], None, None
    d.load = d.store = 0
    d.sets_flags = d.compare = d.signed = d.unmodeled = False
    d.check_reg = None
    ins = next(md.disasm(code, pc), None)
    if ins is None:
        d.size, d.text, d.skip, d.unmodeled = 2, "?", True, True
        return d
    d.size, d.text = ins.size, f"{ins.mnemonic} {ins.op_str}"
    if ins.id in NO_LABEL_EFFECT:
        d.skip = True
        return d
    ops = list(ins.operands)
    mem = next((o for o in ops if o.type == A.ARM_OP_MEM), None)
    if mem is not None:
        d.mem = (value_idx(mem.mem.base), value_idx(mem.mem.index) if mem.mem.index else None,
                 mem.mem.lshift or (mem.shift.value if mem.shift.type == A.ARM_SFT_LSL else 0),
                 mem.mem.disp, -1 if mem.subtracted else 1,
                 bool(ins.post_index))
    if ins.id in MULTI:
        first, is_load, start = MULTI[ins.id]
        regs = [o for o in ops[first:] if o.type == A.ARM_OP_REG]
        if ins.id in (A.ARM_INS_LDRD, A.ARM_INS_STRD):
            regs = regs[:2]
        slots = []
        for o in regs:
            slots.extend(label_idx(o.reg) or (None,))  # the program counter still takes a slot
        base = value_idx(ops[0].reg) if start.startswith("base") else None
        d.multi = (is_load, start, base, slots)
        return d
    for o in ops:
        if o.type != A.ARM_OP_REG:
            continue
        if o.access & CS_AC_READ:
            d.src.extend(label_idx(o.reg))
        if o.access & CS_AC_WRITE:
            d.dst.extend(label_idx(o.reg))
        if A.ARM_SFT_ASR_REG <= o.shift.type <= A.ARM_SFT_RRX_REG:
            d.src.extend(label_idx(o.shift.value))
    d.src.extend(i for r in ins.regs_read for i in label_idx(r))
    d.dst.extend(i for r in ins.regs_write for i in label_idx(r) if i != FLAGS)
    d.sets_flags = bool(ins.update_flags) or any(FLAGS in label_idx(r) for r in ins.regs_write)
    d.compare = ins.id in COMPARE
    if ins.id in CARRY_IN:
        d.src.append(FLAGS)
    if ins.id in (A.ARM_INS_EOR, A.ARM_INS_SUB):  # x ^ x and x - x are constants
        r = [o for o in ops if o.type == A.ARM_OP_REG]
        if len(ops) == len(r) and len(r) in (2, 3) and r[-1].reg == r[-2].reg \
                and r[-1].shift.type == A.ARM_SFT_INVALID:
            d.src = []
    if ins.id in LOAD or ins.id in STORE:
        size = LOAD.get(ins.id) or STORE.get(ins.id)
        if not size:  # vldr, vstr: by the register's width
            size = 8 if A.ARM_REG_D0 <= ops[0].reg <= A.ARM_REG_D15 else 4
        d.load, d.store = (size, 0) if ins.id in LOAD else (0, size)
        d.signed = ins.id in SIGNED
        if d.mem and d.mem[5] and d.store:
            # a post-indexed store lists its offset register as read; only operand 0 is data
            d.src = list(label_idx(ops[0].reg))
        d.check_reg = value_idx(ops[0].reg) if size <= 4 else None
        if d.check_reg == 15:
            d.check_reg = None
    elif mem is not None:
        d.unmodeled = True
    d.src = [i for i in d.src if i is not None]
    d.dst = [i for i in d.dst if i is not None]
    return d


def cond_holds(cond, x):
    n, z, c, v = x >> 31 & 1, x >> 30 & 1, x >> 29 & 1, x >> 28 & 1
    r = (z, c, n, v, c and not z, n == v, n == v and not z, 1)[cond >> 1]
    return bool(r) != bool(cond & 1 and cond != 15)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("impl")
    ap.add_argument("--function")
    ap.add_argument("--calls", type=int, default=1)
    ap.add_argument("--no-declassify", action="store_true")
    ap.add_argument("--no-lower", action="store_true")
    ap.add_argument("--port", type=int, default=47181)
    ap.add_argument("--top", type=int, default=12)
    ap.add_argument("--max-steps", type=int, default=0, help="end the trace early")
    a = ap.parse_args()
    out_dir = f"{HERE}/out"
    os.makedirs(out_dir, exist_ok=True)

    # The checking binary, then the normal one again, so obj/ and elf/ hold the normal build.
    name = a.impl.strip("/").replace("/", "_") + "_test.elf"
    target = f"elf/{name}"
    make = ["make", "PLATFORM=mps2-an386", "-W", "common/crypto_declassify.h",
            "-W", "common/crypto_declassify.c", target]
    subprocess.run(make, check=True, stdout=subprocess.DEVNULL,
                   env=dict(os.environ, CPPFLAGS="-DPQM4_TRACE_LABELS"))
    elf = f"{out_dir}/labels_{name}"
    shutil.copy(target, elf)
    subprocess.run(make, check=True, stdout=subprocess.DEVNULL)

    syms = elf_symbols(elf)
    addr = {n: ad for ad, _, n in syms}
    if any(m not in addr for m in MARKERS):
        sys.exit(f"{elf}: no label marker in the binary; the implementation uses no label")
    marker = {addr[m]: k for k, m in enumerate(MARKERS)}

    def where(pc):
        best = None
        for ad, _, n in syms:
            if ad <= pc:
                best = (ad, n)
            else:
                break
        return (best[1], pc - best[0]) if best else ("?", 0)

    def lines(pcs):
        tool = shutil.which("arm-none-eabi-addr2line")
        if not tool or not pcs:
            return {}
        o = subprocess.run([tool, "-e", elf] + [hex(p) for p in pcs],
                           capture_output=True, text=True).stdout.splitlines()
        return {p: os.path.relpath(l.split(" ")[0]) if l[:1] == "/" else l
                for p, l in zip(pcs, o)}

    def start():
        return subprocess.Popen(
            ["qemu-system-arm", "-M", "mps2-an386", "-nographic", "-semihosting", "-kernel",
             elf, "-S", "-gdb", f"tcp:127.0.0.1:{a.port}"],
            stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)

    def regs(g):
        return struct.unpack("<17I", bytes.fromhex(g.cmd(b"g")[:136].decode()))

    # The traced function: the one that makes the first label call.
    fn = a.function
    if not fn:
        q = start()
        try:
            g = Rsp(a.port)
            g.cmd(b"?")
            for m in marker:
                g.ok(b"Z1,%x,2" % m)
            g.cmd(b"c")
            r = regs(g)
            if r[15] & ~1 not in marker:
                sys.exit("the run made no label call")
            fn = where(r[14] & ~1)[0]
        finally:
            q.kill()
            q.wait()
            time.sleep(0.2)
    if fn not in addr:
        sys.exit(f"{elf}: no function symbol {fn}")
    func = addr[fn]

    md = Cs(CS_ARCH_ARM, CS_MODE_THUMB | CS_MODE_MCLASS)
    md.detail = True
    cache = {}
    T = [0] * NREG
    shadow = {}  # address -> label of a labeled byte: CLASSIFIED or ABS
    regions = []
    secret_regions = []  # checked for intermediate secrets only
    # (output kind, pc) -> stores, bytes, lowest offset, highest offset
    viol = collections.defaultdict(lambda: [0, 0, 1 << 32, 0])
    marks = collections.defaultdict(lambda: [0, 0, 0])  # (kind, lr) -> calls, bytes, labeled
    unmodeled = collections.Counter()
    stat = collections.Counter()

    def put(ad, n, t, pc):
        """A store of n bytes with label t by the instruction at pc."""
        for i in range(ad, ad + n):
            if t:
                shadow[i] = t
            else:
                shadow.pop(i, None)
        for kind, regs, bad in (("public", regions, t != 0), ("secret", secret_regions, t == ABS)):
          for base, length in regs:
            lo, hi = max(ad, base), min(ad + n, base + length)
            if lo < hi:
                stat[kind + "_bytes"] += hi - lo
                if bad:
                    v = viol[(kind, pc)]
                    v[0] += 1
                    v[1] += hi - lo
                    v[2] = min(v[2], lo - base)
                    v[3] = max(v[3], hi - 1 - base)

    def get(ad, n):
        t = 0
        for i in range(ad, ad + n):
            t |= shadow.get(i, 0)
        return t

    print(f"{elf}, {fn}, " + subprocess.run(["qemu-system-arm", "--version"],
          capture_output=True, text=True).stdout.splitlines()[0])
    q = start()
    try:
        g = Rsp(a.port)
        g.cmd(b"?")
        t0 = time.time()
        for call in range(1, a.calls + 1):
            g.ok(b"Z1,%x,2" % func)
            g.cmd(b"c")
            r = regs(g)
            if r[15] & ~1 != func:
                sys.exit(f"call {call}: stopped at {r[15]:#x}, not at {fn}")
            if not r[16] >> 24 & 1:
                sys.exit("the register dump does not carry xpsr where expected")
            g.ok(b"z1,%x,2" % func)
            ret = r[14] & ~1
            pending = None  # an address check of the previous instruction
            while True:
                pc = r[15] & ~1
                if pending:
                    kind, d, ad, want = pending
                    pending = None
                    now = int.from_bytes(g.mem(ad, d.load or d.store), "little")
                    if kind == "load":
                        size = d.load
                        if d.signed and now >> (8 * size - 1):
                            now |= (0xFFFFFFFF >> (8 * size)) << (8 * size)
                        ok = now == r[d.check_reg]
                    else:
                        ok = now == want
                    stat["address checks"] += 1
                    if not ok:
                        stat["address check failures"] += 1
                        unmodeled[f"address of: {d.text}"] += 1
                if pc == ret:
                    break
                stat["steps"] += 1
                if a.max_steps and stat["steps"] > a.max_steps:
                    print(f"stopped early after {a.max_steps} steps (--max-steps)")
                    break
                if stat["steps"] % 500000 == 0:
                    n, off = where(pc)
                    print(f"  .. {stat['steps']} steps, {time.time() - t0:.0f} s, at {n}+{off:#x}",
                          file=sys.stderr, flush=True)
                if pc in marker:
                    k, p, n, lr = marker[pc], r[0], r[1], r[14] & ~1
                    m = marks[(k, lr)]
                    m[0] += 1
                    m[1] += n
                    m[2] += sum(1 for i in range(p, p + n) if i in shadow)
                    if k == 0:
                        shadow.update((i, CLASSIFIED) for i in range(p, p + n)
                                      if not (a.no_lower and shadow.get(i) == ABS))
                    elif k == 4:
                        shadow.update((i, ABS) for i in range(p, p + n))
                    elif k == 1:
                        if not a.no_declassify:
                            for i in range(p, p + n):
                                shadow.pop(i, None)
                    elif k == 2:
                        if (p, n) not in regions:
                            regions.append((p, n))
                    elif k == 3 and (p, n) not in secret_regions:
                        secret_regions.append((p, n))
                d = cache.get(pc)
                if d is None:
                    d = cache[pc] = decode(md, pc, bytes(g.mem(pc, 4)))
                    if d.unmodeled:
                        unmodeled[d.text.split()[0]] += 0
                if d.unmodeled:
                    unmodeled[d.text.split()[0]] += 1
                x = r[16]
                it = (x >> 8 & 0xFC) | (x >> 25 & 3)
                in_it = bool(it & 0xF)
                runs = cond_holds(it >> 4, x) if in_it else True
                stat["in an IT block"] += in_it
                stat["in an IT block, not executed"] += in_it and not runs

                def address():
                    base, index, lshift, disp, sign, post = d.mem
                    b = (pc + 4) & ~3 if base == 15 else r[base]
                    if post:
                        return b
                    off = disp + (sign * (r[index] << lshift) if index is not None else 0)
                    return (b + off) & 0xFFFFFFFF

                if d.skip:
                    pass
                elif d.multi:
                    is_load, start_at, base, slots = d.multi
                    if runs:
                        n = 4 * len(slots)
                        ad = {"sp": r[13], "sp-": r[13] - n, "base": r[base] if base is not None
                              else 0, "base-": (r[base] if base is not None else 0) - n,
                              "mem": address() if d.mem else 0}[start_at] & 0xFFFFFFFF
                        for k, idx in enumerate(slots):
                            if is_load:
                                if idx is not None:
                                    T[idx] = get(ad + 4 * k, 4)
                            else:
                                put(ad + 4 * k, 4, T[idx] if idx is not None else 0, pc)
                else:
                    t = 0
                    for i in d.src:
                        t |= T[i]
                    if in_it:
                        t |= T[FLAGS]
                    flags_too = d.sets_flags and not (in_it and d.size == 2 and not d.compare)
                    if not runs:
                        for i in d.dst:
                            T[i] |= T[FLAGS]
                    elif d.store:
                        ad = address()
                        put(ad, d.store, t, pc)
                        if d.check_reg is not None:
                            want = r[d.check_reg] & ((1 << 8 * d.store) - 1)
                            pending = ("store", d, ad, want)
                    else:
                        if d.load:
                            ad = address()
                            if d.mem[0] != 15:
                                t |= get(ad, d.load)
                                if d.check_reg is not None:
                                    pending = ("load", d, ad, None)
                        for i in d.dst:
                            T[i] = t
                        if flags_too:
                            T[FLAGS] = t
                g.cmd(b"s")
                r = regs(g)
            print(f"== call {call} of {fn}: {stat['steps']} instructions stepped so far, "
                  f"{time.time() - t0:.0f} s")
            if a.max_steps and stat["steps"] > a.max_steps:
                break
    finally:
        q.kill()
        q.wait()

    print(f"{len(cache)} distinct instructions; {stat['in an IT block']} steps in an IT block, "
          f"{stat['in an IT block, not executed']} of them not executed; "
          f"{stat['address checks']} address checks, {stat['address check failures']} failed; "
          f"{stat['public_bytes']} bytes stored into public outputs, "
          f"{stat['secret_bytes']} into secret outputs")
    for text, n in unmodeled.most_common():
        print(f"  WARNING: not modeled, {n} steps: {text}")
    for base, length in regions:
        print(f"public output at {base:#x}, {length} bytes")
    for base, length in secret_regions:
        print(f"secret output at {base:#x}, {length} bytes")
    ln = lines(sorted({lr for _, lr in marks}))
    print("labels, by call site (calls, bytes named, bytes that carried the label before):")
    for (k, lr), m in sorted(marks.items()):
        n, off = where(lr)
        print(f"  {KINDS[k]:13s} returns to {lr:#x} {n}+{off:#x} {ln.get(lr, '')}: "
              f"{m[0]} calls, {m[1]} bytes, {m[2]} labeled")
    for kind, what in (("public", "classified data into a public output"),
                       ("secret", "an intermediate secret into a secret output")):
        vs = {pc: v for (k, pc), v in viol.items() if k == kind}
        total = sum(v[1] for v in vs.values())
        print(f"{'WARNING: ' if total else ''}stores of {what}: "
              f"{sum(v[0] for v in vs.values())} stores, {total} bytes, "
              f"at {len(vs)} program counters")
        ln = lines(sorted(vs))
        for pc, v in sorted(vs.items(), key=lambda kv: -kv[1][0])[:a.top]:
            n, off = where(pc)
            print(f"  {v[0]:6d} stores, {v[1]:6d} bytes at {pc:#x} {n}+{off:#x} "
                  f"{ln.get(pc, '')}: offsets {v[2]}..{v[3]}")
        byf = collections.Counter()
        for pc, v in vs.items():
            byf[where(pc)[0]] += v[1]
        if byf:
            print("  bytes by function: " + ", ".join(f"{k} {n}" for k, n in byf.most_common()))

if __name__ == "__main__":
    main()

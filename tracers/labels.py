#!/usr/bin/env python3
# SPDX-License-Identifier: Unlicense
# Follows secrecy labels through one call of an implementation under an emulator and reports
# every store of classified data into an output declared public, and every store of an
# intermediate secret into any declared output.
#
# Usage (repo root):
#   python3 tracers/labels.py <implementation dir> [--function NAME] [--calls N]
#       [--isa NAME] [--no-declassify] [--no-lower] [--port P]
#   e.g. python3 tracers/labels.py crypto_sign/ml-dsa-44/m4fstack
# Labels are the five macros of common/crypto_declassify.h. The traced function is the one
# that makes the first label call, unless --function names it.
# --isa names the instruction set, a module of tracers/isa/ (default armv7m); it brings the
#   platform, the emulator and the effect of each instruction on labels.
# --no-declassify is a control run: declassify labels are ignored, so everything derived from
#   classified data is reported.
# --no-lower is the control run for intermediate secrets: crypto_classify does not lower
#   an intermediate secret, so everything derived from one is reported in every output.
#
# How: it builds the test binary with PQM4_TRACE_LABELS (then rebuilds the normal one), runs
# it under the emulator's gdb stub, and single-steps the traced call. Before each step it
# reads the registers and asks the instruction set what the instruction does to labels.
# This file knows the labels and the rules; it knows no instruction set:
#   - one label per label slot (a register) and per byte of memory: none, classified, or
#     intermediate secret; a result takes the strictest label of its inputs;
#   - at a label call, the named memory takes the label; an output is recorded;
#   - a store into a public output must carry no label; a store into a secret output must
#     not carry the intermediate-secret label.
# Stepping is slow: expect ten thousand instructions per second.
import argparse, collections, os, shutil, subprocess, sys, time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import gdbstub  # noqa: E402
import isa as isas  # noqa: E402

CLASSIFIED, ABS = 1, 3  # labels; the bitwise OR of two is the stricter one
MARKERS = ["crypto_label_classify", "crypto_label_declassify", "crypto_label_public_output",
           "crypto_label_secret_output", "crypto_label_abs_classify"]
KINDS = ["classify", "declassify", "public_output", "secret_output", "abs_classify"]


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("impl")
    ap.add_argument("--function")
    ap.add_argument("--calls", type=int, default=1)
    ap.add_argument("--isa", default=isas.DEFAULT)
    ap.add_argument("--no-declassify", action="store_true")
    ap.add_argument("--no-lower", action="store_true")
    ap.add_argument("--port", type=int, default=47181)
    ap.add_argument("--top", type=int, default=12)
    ap.add_argument("--max-steps", type=int, default=0, help="end the trace early")
    a = ap.parse_args()
    isa = isas.load(a.isa)
    out_dir = f"{HERE}/out"
    os.makedirs(out_dir, exist_ok=True)

    # The checking binary, then the normal one again, so obj/ and elf/ hold the normal build.
    name = a.impl.strip("/").replace("/", "_") + "_test.elf"
    target = f"elf/{name}"
    make = ["make", f"PLATFORM={isa.platform}", "-W", "common/crypto_declassify.h",
            "-W", "common/crypto_declassify.c", target]
    subprocess.run(make, check=True, stdout=subprocess.DEVNULL,
                   env=dict(os.environ, CPPFLAGS="-DPQM4_TRACE_LABELS"))
    elf = f"{out_dir}/labels_{name}"
    shutil.copy(target, elf)
    subprocess.run(make, check=True, stdout=subprocess.DEVNULL)

    sym = gdbstub.Symbols(elf, isa)
    if any(m not in sym.addr for m in MARKERS):
        sys.exit(f"{elf}: no label marker in the binary; the implementation uses no label")
    marker = {sym.addr[m]: k for k, m in enumerate(MARKERS)}

    # The traced function: the one that makes the first label call.
    fn = a.function
    if not fn:
        q = gdbstub.start(isa, elf, a.port)
        try:
            g = gdbstub.Rsp(a.port)
            g.cmd(b"?")
            for m in marker:
                g.breakpoint(isa, m)
            g.cmd(b"c")
            r = isa.regs(g)
            if isa.pc(r) not in marker:
                sys.exit("the run made no label call")
            fn = sym.where(isa.return_address(r))[0]
        finally:
            gdbstub.stop(q)
    if fn not in sym.addr:
        sys.exit(f"{elf}: no function symbol {fn}")
    func = sym.addr[fn]

    cache = {}
    T = [0] * isa.slots  # the label of each label slot
    shadow = {}  # address -> label of a labeled byte: CLASSIFIED or ABS
    regions = []
    secret_regions = []  # checked for intermediate secrets only
    # (output kind, pc) -> stores, bytes, lowest offset, highest offset
    viol = collections.defaultdict(lambda: [0, 0, 1 << 32, 0])
    marks = collections.defaultdict(lambda: [0, 0, 0])  # (kind, lr) -> calls, bytes, labeled
    unmodeled = collections.Counter()
    stat = collections.Counter()
    tags = collections.Counter()  # what the instruction set reports about the steps

    def put(ad, n, t, pc):
        """A store of n bytes with label t by the instruction at pc."""
        for i in range(ad, ad + n):
            if t:
                shadow[i] = t
            else:
                shadow.pop(i, None)
        for kind, outs, bad in (("public", regions, t != 0), ("secret", secret_regions, t == ABS)):
            for base, length in outs:
                lo, hi = max(ad, base), min(ad + n, base + length)
                if lo < hi:
                    stat[kind + "_bytes"] += hi - lo
                    if bad:
                        v = viol[(kind, pc)]
                        v[0] += 1
                        v[1] += hi - lo
                        v[2] = min(v[2], lo - base)
                        v[3] = max(v[3], hi - 1 - base)

    def join(slots, mems=()):
        t = 0
        for i in slots:
            t |= T[i]
        for ad, n in mems:
            for i in range(ad, ad + n):
                t |= shadow.get(i, 0)
        return t

    print(f"{elf}, {fn}, {isa.name}, {gdbstub.emulator_version(isa)}")
    q = gdbstub.start(isa, elf, a.port)
    try:
        g = gdbstub.Rsp(a.port)
        g.cmd(b"?")
        t0 = time.time()
        for call in range(1, a.calls + 1):
            g.breakpoint(isa, func)
            g.cmd(b"c")
            r = isa.regs(g)
            if isa.pc(r) != func:
                sys.exit(f"call {call}: stopped at {isa.pc(r):#x}, not at {fn}")
            g.breakpoint(isa, func, False)
            ret = isa.return_address(r)
            checks = []  # the address checks of the previous instruction
            while True:
                pc = isa.pc(r)
                for d, ad, n, expect in checks:
                    stat["address checks"] += 1
                    if int.from_bytes(g.mem(ad, n), "little") != expect(r):
                        stat["address check failures"] += 1
                        unmodeled[f"address of: {d.text}"] += 1
                checks = []
                if pc == ret:
                    break
                stat["steps"] += 1
                if a.max_steps and stat["steps"] > a.max_steps:
                    print(f"stopped early after {a.max_steps} steps (--max-steps)")
                    break
                if stat["steps"] % 500000 == 0:
                    print(f"  .. {stat['steps']} steps, {time.time() - t0:.0f} s, at {sym.at(pc)}",
                          file=sys.stderr, flush=True)
                if pc in marker:
                    k, p, n = marker[pc], isa.arg(r, 0), isa.arg(r, 1)
                    lr = isa.return_address(r)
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
                    d = cache[pc] = isa.decode(pc, g.mem(pc, isa.code_bytes))
                if d.unmodeled:
                    unmodeled[d.text.split()[0]] += 1
                ops, step_tags = isa.effects(d, r)
                for tag in step_tags:
                    tags[tag] += 1
                for op in ops:
                    if op[0] == "set":
                        t = join(op[2], op[3])
                        for i in op[1]:
                            T[i] = t
                    elif op[0] == "or":
                        t = join(op[2])
                        for i in op[1]:
                            T[i] |= t
                    elif op[0] == "store":
                        put(op[1], op[2], join(op[3]), pc)
                    elif op[0] == "check":
                        checks.append((d, op[1], op[2], op[3]))
                    else:
                        sys.exit(f"{isa.name}: unknown effect {op[0]!r}")
                g.cmd(b"s")
                r = isa.regs(g)
            print(f"== call {call} of {fn}: {stat['steps']} instructions stepped so far, "
                  f"{time.time() - t0:.0f} s")
            if a.max_steps and stat["steps"] > a.max_steps:
                break
    finally:
        gdbstub.stop(q)

    print(f"{len(cache)} distinct instructions; "
          + "".join(f"{n} steps {tag}; " for tag, n in sorted(tags.items()))
          + f"{stat['address checks']} address checks, {stat['address check failures']} failed; "
          f"{stat['public_bytes']} bytes stored into public outputs, "
          f"{stat['secret_bytes']} into secret outputs")
    for text, n in unmodeled.most_common():
        print(f"  WARNING: not modeled, {n} steps: {text}")
    for base, length in regions:
        print(f"public output at {base:#x}, {length} bytes")
    for base, length in secret_regions:
        print(f"secret output at {base:#x}, {length} bytes")
    ln = sym.lines(sorted({lr for _, lr in marks}))
    print("labels, by call site (calls, bytes named, bytes that carried the label before):")
    for (k, lr), m in sorted(marks.items()):
        print(f"  {KINDS[k]:13s} returns to {lr:#x} {sym.at(lr)} {ln.get(lr, '')}: "
              f"{m[0]} calls, {m[1]} bytes, {m[2]} labeled")
    for kind, what in (("public", "classified data into a public output"),
                       ("secret", "an intermediate secret into a secret output")):
        vs = {pc: v for (k, pc), v in viol.items() if k == kind}
        total = sum(v[1] for v in vs.values())
        print(f"{'WARNING: ' if total else ''}stores of {what}: "
              f"{sum(v[0] for v in vs.values())} stores, {total} bytes, "
              f"at {len(vs)} program counters")
        ln = sym.lines(sorted(vs))
        for pc, v in sorted(vs.items(), key=lambda kv: -kv[1][0])[:a.top]:
            print(f"  {v[0]:6d} stores, {v[1]:6d} bytes at {pc:#x} {sym.at(pc)} "
                  f"{ln.get(pc, '')}: offsets {v[2]}..{v[3]}")
        byf = collections.Counter()
        for pc, v in vs.items():
            byf[sym.where(pc)[0]] += v[1]
        if byf:
            print("  bytes by function: " + ", ".join(f"{k} {n}" for k, n in byf.most_common()))


if __name__ == "__main__":
    main()

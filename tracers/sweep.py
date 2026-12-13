#!/usr/bin/env python3
# SPDX-License-Identifier: Unlicense
# Runs writes.py over the signing function of every implementation of the given signature
# schemes that builds for the instruction set's platform, and tabulates the stores of non-final values into the
# signature. One line per implementation in tracers/out/sweep.tsv, the full trace output in
# tracers/out/logs/. Builds with the tree's make; report only.
#
# Usage (repo root): python3 tracers/sweep.py [--jobs N] [--timeout S] [--isa NAME]
#                    [<scheme dir>...]
#   a scheme dir is e.g. crypto_sign/ml-dsa-44; without any, one parameter set per family.
import argparse, concurrent.futures, os, signal, subprocess, sys, threading, time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from gdbstub import elf_symbols  # noqa: E402
import isa as isas  # noqa: E402

DEFAULT = """
crypto_sign/aimer128f crypto_sign/cross-rsdp-1-fast crypto_sign/cross-rsdpg-1-small
crypto_sign/fndsa_provisional-512 crypto_sign/haetae2 crypto_sign/mayo1 crypto_sign/ml-dsa-44
crypto_sign/ov-Ip crypto_sign/perk-128-fast-3
mupq/crypto_sign/aimer128f mupq/crypto_sign/cross-rsdp-1-fast
mupq/crypto_sign/cross-rsdpg-1-small mupq/crypto_sign/fndsa_provisional-512
mupq/crypto_sign/haetae2 mupq/crypto_sign/hawk512 mupq/crypto_sign/mayo1
mupq/crypto_sign/mirith_Ia_fast mupq/crypto_sign/mirith_hypercube_Ia_fast
mupq/crypto_sign/mqom_cat1_gf31_fast mupq/crypto_sign/ov-Ip mupq/crypto_sign/perk-128-fast-3
mupq/crypto_sign/slh-dsa-shake-128f mupq/crypto_sign/slh-dsa-sha2-128f
mupq/crypto_sign/snova-24-5-16-4-ssk
mupq/pqclean/crypto_sign/falcon-512 mupq/pqclean/crypto_sign/ml-dsa-44
mupq/pqclean/crypto_sign/sphincs-shake-128f-simple
""".split()

ap = argparse.ArgumentParser()
ap.add_argument("schemes", nargs="*")
ap.add_argument("--jobs", type=int, default=4)
ap.add_argument("--timeout", type=int, default=900)
ap.add_argument("--isa", default=isas.DEFAULT)
a = ap.parse_args()
isa = isas.load(a.isa)

impls = []
for s in a.schemes or DEFAULT:
    if not os.path.isdir(s):
        print(f"{s}: no such scheme directory", file=sys.stderr)
        continue
    for i in sorted(os.listdir(s)):
        if os.path.exists(f"{s}/{i}/api.h") and i not in ("avx2", "aarch64"):
            impls.append(f"{s}/{i}")

os.makedirs(f"{HERE}/out/logs", exist_ok=True)
tsv = open(f"{HERE}/out/sweep.tsv", "a")
lock = threading.Lock()
make_lock = threading.Lock()


def run(job):
    k, impl = job
    name = impl.replace("/", "_")
    elf = f"elf/{name}_test.elf"
    t0 = time.time()

    def done(status, cells=()):
        line = "\t".join([impl, status, f"{time.time() - t0:.0f}", *map(str, cells)])
        with lock:
            tsv.write(line + "\n")
            tsv.flush()
            print(line, flush=True)

    with make_lock:  # one make at a time: the builds share obj/
        b = subprocess.run(["make", f"PLATFORM={isa.platform}", elf], capture_output=True, text=True)
    if b.returncode or not os.path.exists(elf):
        return done("no build", [b.stderr.strip().splitlines()[-1][:120] if b.stderr.strip() else ""])
    names = [n for _, _, n in elf_symbols(elf)]
    func = next((n for n in names if n == "crypto_sign" or n.endswith("_crypto_sign")), None) \
        or next((n for n in names if n.endswith("crypto_sign_ctx")), None)
    if not func:
        return done("no crypto_sign symbol")
    log = open(f"{HERE}/out/logs/{name}.log", "w")
    p = subprocess.Popen(
        [sys.executable, f"{HERE}/writes.py", elf, func, "sig=r0:@r1-32", "--isa", a.isa,
         "--port", str(47200 + k)],
        stdout=log, stderr=subprocess.DEVNULL, start_new_session=True)
    try:
        p.wait(timeout=a.timeout)
    except subprocess.TimeoutExpired:
        os.killpg(p.pid, signal.SIGKILL)  # the tracer and its own qemu
        p.wait()
        return done(f"no result within {a.timeout} s (the timeout)", [func])
    log.close()
    res = [l.split("\t") for l in open(log.name) if l.startswith("RESULT\t")]
    if p.returncode or not res:
        return done(f"tracer exit {p.returncode}", [func])
    # columns after the function: bytes, self-check, byte stores, bytes never written, written
    # once, written more than once, most writes of one byte, rewritten bytes that only held bits
    # of the final byte, stores of a non-final value, stores of a value not a subset of the
    # final byte, offsets of those, undecoded store stops, functions that rewrite, functions
    # that store a non-subset value
    done("ok", [func] + [c.strip() for c in res[0]][3:])


with concurrent.futures.ThreadPoolExecutor(a.jobs) as ex:
    list(ex.map(run, enumerate(impls)))

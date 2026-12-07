#!/usr/bin/env python3
# Regenerate results/<type>/summary.md (the reproduced rows, in the format of
# the old benchmarks.md) and results/<type>/<family>.md (one per reproduced
# family) from the records alone. legacy.md is never written here.
# One record per family and type, in <runs>/<family>/<type>/:
#   converted.md    that type's section of `convert_benchmarks.py md`, the
#                   family's rows only (written by results/record.py)
#   conditions.txt  date, pqm4 commit, mupq commit, toolchain
#   commands.txt    the commands that reproduce the record, at the measured
#                   commit, from the run to this script
#   <impl>/         optional, one per implementation whose rows come from a
#                   later run: its conditions.txt and commands.txt, for the
#                   rows of that implementation in converted.md
# A re-measurement replaces the record's folder.
# Usage: python3 results/build.py <runs> <results>
#   reads the records under <runs>, writes <results>/<type>/summary.md and
#   <results>/<type>/<family>.md; e.g. python3 results/build.py results/runs results
import os, re, sys
if len(sys.argv) != 3:
    sys.exit("usage: build.py <runs> <results>")
RUNS, RESULTS = sys.argv[1], sys.argv[2]
TYPES = {"speed": "Speed Evaluation", "stack": "Memory Evaluation",
         "hashing": "Hashing Evaluation", "size": "Size Evaluation"}

def sections(text):
    """'## Sub' -> non-empty lines, within the one '# ' section of a record."""
    out, sub = {}, None
    for line in text.splitlines():
        if line.startswith("## "):
            sub = line[3:].strip(); out[sub] = []
        elif sub and line.strip():
            out[sub].append(line)
    return out

def run_of(r):
    """conditions and commands of the run in folder r"""
    cmds = open(f"{r}/commands.txt").read().rstrip("\n")
    return dict(cond=open(f"{r}/conditions.txt").read().splitlines(),
                cmds=cmds,
                iterations=re.search(r"benchmarks\.py .*-i (\d+)", cmds).group(1))

def load(r):
    run = run_of(r)
    run["tables"] = sections(open(f"{r}/converted.md").read())
    # implementations whose rows come from a later run, each with its own folder
    run["parts"] = {d: run_of(f"{r}/{d}") for d in sorted(os.listdir(r))
                    if os.path.isfile(f"{r}/{d}/conditions.txt")}
    return run

def toolchain(cond):
    return next(l for l in cond if l.startswith("arm-none-eabi-gcc"))

families = sorted(os.listdir(RUNS))
runs = {}
for fam in families:
    for t in TYPES:
        r = f"{RUNS}/{fam}/{t}"
        if not os.path.isdir(r):
            continue
        # a record cut by record.py before its conditions and commands are written
        # (a family recorded for the first time) is left out, not an error
        missing = [f for f in ("converted.md", "conditions.txt", "commands.txt")
                   if not os.path.isfile(f"{r}/{f}")]
        if missing:
            print(f"{r}: skipped, no {' or '.join(missing)}")
            continue
        runs[(fam, t)] = load(r)
families = sorted({fam for fam, _ in runs})

for stem, title in TYPES.items():
    out = f"{RESULTS}/{stem}"
    os.makedirs(out, exist_ok=True)
    mine = [runs[(fam, stem)] for fam in families if (fam, stem) in runs]
    summary = [f"# {title} (reproduced)"]
    for sub in ("Key Encapsulation Schemes", "Signature Schemes"):
        have = [run["tables"][sub] for run in mine if sub in run["tables"]]
        if have:
            summary += [f"## {sub}", *have[0][:2],
                        *[l for rows in have for l in rows[2:]]]
    with open(f"{out}/summary.md", "w") as f:
        f.write("\n".join(summary) + "\n")
    for fam in families:
        if (fam, stem) not in runs:
            continue
        run = runs[(fam, stem)]
        cond, parts = run["cond"], run["parts"]
        but = ""
        if parts:
            but = ", rows of all implementations but " + \
                  ", ".join(f"`{p}`" for p in parts)
        body = [f"# {title}: {fam}", "",
                f"- Commit: `{cond[1]}` (mupq `{cond[2]}`){but}",
                f"- Date: {cond[0]}"]
        for p, part in parts.items():
            pc = part["cond"]
            body += [f"- Commit of the `{p}` rows: `{pc[1]}` (mupq `{pc[2]}`)",
                     f"- Date of the `{p}` rows: {pc[0]}"]
        body += ["- Platform: `nucleo-l4r5zi`",
                 f"- Toolchain: {toolchain(cond)}"]
        for p, part in parts.items():
            if toolchain(part["cond"]) != toolchain(cond):
                body.append(f"- Toolchain of the `{p}` rows: {toolchain(part['cond'])}")
        body.append("- Build: `--opt speed` (`-O3 -g3`), each implementation compiled as"
                    " one translation unit (`AIO=1`), no LTO")
        if stem in ("speed", "hashing"):
            body.append("- Clock: 20 MHz (`CLOCK_BENCHMARK`)")
        if stem != "size":
            body.append(f"- Iterations: {run['iterations']}")
            for p, part in parts.items():
                if part["iterations"] != run["iterations"]:
                    body.append(f"- Iterations of the `{p}` rows: {part['iterations']}")
        for sub, rows in run["tables"].items():
            body += ["", f"## {sub}", "", *rows]
        blocks = [("Reproducing", run)] + \
                 [(f"Reproducing the `{p}` rows", part) for p, part in parts.items()]
        for heading, r in blocks:
            body += ["", f"## {heading}", "", "```sh",
                     "git clone --recursive https://github.com/mupq/pqm4.git && cd pqm4",
                     f"git checkout {r['cond'][1]}",
                     "git submodule update --init --recursive",
                     r["cmds"], "```"]
        body.append("")
        with open(f"{out}/{fam}.md", "w") as f:
            f.write("\n".join(body))
print(f"{RESULTS}: {sum(1 for _ in runs)} records")

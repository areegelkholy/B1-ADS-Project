#!/usr/bin/env python3
"""Builds gui/viewer.html, the TISA-16 Learning Lab.

It runs OUR OWN programs, then bakes their real output into one HTML file:
  - asm  -> assembles the demo programs and the broken programs
  - sim --trace -> saves every step of each run (registers, memory, pipeline)
  - bench_symbols -> the hash table vs list benchmark

Usage (from the project folder, after `make`):
    python3 gui/build_gui.py
Then open gui/viewer.html in any browser. It needs no internet and no install.
"""
import json
import os
import re
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
os.chdir(ROOT)
OUT_DIR = os.path.join(ROOT, "gui", "traces")
os.makedirs(OUT_DIR, exist_ok=True)


def run(cmd):
    return subprocess.run(cmd, capture_output=True, text=True).stdout


PROGRAMS = [
    dict(id="fibonacci", title="Fibonacci", asm="tests/programs/fibonacci.asm", ints=None,
         blurb="Prints the first 15 Fibonacci numbers: 0, 1, 1, 2, 3, 5 ... 377. A loop that repeats the same few instructions.",
         watch=["R1 holds the number being printed, R2 the next one.",
                "The same lines run again and again: see the Hot spots panel.",
                "The Output panel fills up as OUT runs."]),
    dict(id="factorial", title="Factorial", asm="tests/programs/factorial.asm", ints=None,
         blurb="Prints 1! to 7! with a subroutine. TISA-16 has no multiply instruction, so the program builds multiplication from additions.",
         watch=["CALL puts a return address on the Stack panel; RET takes it off.",
                "PUSH and POP save registers on the stack and restore them."]),
    dict(id="bubble", title="Bubble sort", asm="tests/programs/bubble.asm", ints=None,
         blurb="Sorts 8 numbers stored in memory, then prints them in order.",
         watch=["Watch the green cells in the Memory grid: that is where numbers swap places.",
                "LW reads a number from memory, SW writes one back."]),
    dict(id="macros", title="Macros", asm="tests/programs/macros.asm", ints=None,
         blurb="A macro is a reusable snippet. The assembler replaces every macro call by its body before it does anything else, so the CPU only ever sees normal instructions.",
         watch=["There is no 'swap' or 'absval' instruction here: each one was expanded into real instructions.",
                "Expected output: 5, 3, 30, 25."]),
    dict(id="interrupts", title="Interrupts", asm="tests/programs/interrupts.asm", ints="tests/programs/interrupts.txt",
         blurb="The main loop counts to 50. Twice, an interrupt arrives from outside; the CPU pauses the loop, runs a handler that prints the counter, then carries on.",
         watch=["Look for the yellow ⚡ banner in the explanation box.",
                "The Stack panel shows the saved return address and flags during the handler."]),
]

ERRORS = [
    dict(id="multiple", file="multiple.asm", title="4 mistakes", path="tests/programs/errors/multiple.asm", kind="assemble",
         why="A bad label, an unknown instruction, a name that was never defined and a register that does not exist."),
    dict(id="range", file="range.asm", title="Numbers too big", path="tests/programs/errors/range.asm", kind="assemble",
         why="Each instruction has a limited number of bits for its constant, so the assembler checks every one."),
    dict(id="undefined", file="undefined_symbol.asm", title="A typo in a label", path="tests/programs/errors/undefined_symbol.asm", kind="assemble",
         why="'lop' was typed instead of 'loop'. Two passes are needed because a label can be used before it is defined."),
    dict(id="operands", file="operand_count.asm", title="Wrong operand count", path="tests/programs/errors/operand_count.asm", kind="assemble",
         why="ADD needs three registers, RET needs none."),
    dict(id="pop", file="pop_empty.asm", title="Pop from an empty stack", path="tests/programs/runtime/pop_empty.asm", kind="runtime",
         why="Two values were pushed but three were popped."),
    dict(id="lw", file="lw_outside.asm", title="Reading outside memory", path="tests/programs/runtime/lw_outside.asm", kind="runtime",
         why="R1 became 0x0190, but the memory only has addresses 0x00 to 0xFF."),
]

data = {"programs": [], "errors": [], "bench": []}

for p in PROGRAMS:
    base = p["asm"][:-4]
    print(run(["./asm", p["asm"]]).strip())
    hexf = base + ".hex"
    cmd = ["./sim", "--trace", os.path.join(OUT_DIR, p["id"] + ".json"), hexf]
    if p["ints"]:
        cmd.append(p["ints"])
    print(run(cmd).strip())
    with open(os.path.join(OUT_DIR, p["id"] + ".json")) as f:
        trace = json.load(f)
    # keep the file name short in the page
    trace["program"] = os.path.basename(hexf)
    data["programs"].append(dict(id=p["id"], title=p["title"], blurb=p["blurb"], watch=p["watch"], trace=trace))

for e in ERRORS:
    src = open(e["path"]).read().split("\n")
    while src and src[-1] == "":
        src.pop()
    errs = []
    rest = ""
    if e["kind"] == "assemble":
        text = run(["./asm", e["path"]])
        for m in re.finditer(r"line (\d+): error: (.*)", text):
            errs.append(dict(line=int(m.group(1)), msg=m.group(2)))
    else:
        run(["./asm", e["path"]])
        text = run(["./sim", e["path"][:-4] + ".hex"])
        lines = text.strip().split("\n")
        errs.append(dict(line=0, msg=lines[0]))
        rest = "\n".join(lines[1:])
    data["errors"].append(dict(id=e["id"], file=e["file"], title=e["title"], kind=e["kind"], why=e["why"],
                               source=src, errors=errs, rest=rest))

# benchmark: only if it was built (make bench). Timings are noisy, so we take
# the median of 5 runs for every row.
if os.path.exists("bench_symbols"):
    runs = []
    for _ in range(5):
        rows = []
        for line in run(["./bench_symbols"]).split("\n"):
            m = re.match(r"(\d+)\s+([\d.eE+-]+)\s+([\d.eE+-]+)\s+([\d.]+)x", line.strip())
            if m:
                rows.append((int(m.group(1)), float(m.group(2)), float(m.group(3))))
        runs.append(rows)
    for i in range(len(runs[0])):
        n = runs[0][i][0]
        hs = sorted(r[i][1] for r in runs)[len(runs) // 2]
        ls = sorted(r[i][2] for r in runs)[len(runs) // 2]
        ratio = ls / hs
        data["bench"].append(dict(n=n, hash=hs, list=ls, ratio=str(round(ratio)) if ratio >= 20 else ("%.1f" % ratio)))

template = open(os.path.join(ROOT, "gui", "viewer.template.html"), encoding="utf-8").read()
html = template.replace("/*__DATA__*/null", json.dumps(data, separators=(",", ":")))
out = os.path.join(ROOT, "gui", "viewer.html")
open(out, "w", encoding="utf-8").write(html)
print("wrote", out, "(%d KB)" % (len(html) // 1024))

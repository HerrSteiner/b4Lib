"""Run from any directory after building textmorph. Requires Python 3 and Pd."""
from pathlib import Path
import os
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
# Semicolon and comma both delimit messages in Pd. The third row is empty.
dataset = r"0 bass 100 8 \; 10 hat snare \, \; 30 end 90 extra 5 \;"
wide = " ".join(str(i) for i in range(80))
patch = [
    "#N canvas 0 0 800 600 12;",
    "#X obj 10 10 text define -k data;", "#A set " + dataset + ";",
    "#X obj 10 40 text define -k other;", "#A set " + wide + r" \;;",
    "#X obj 10 70 text define empty;",
    "#X obj 10 100 r idx;", "#X obj 10 130 textmorph data;",
    "#X obj 10 160 print RESULT;", "#X obj 160 100 r first;",
    "#X obj 260 100 r count;", "#X obj 360 100 r target;",
    "#X obj 10 200 loadbang;",
]
steps = []
expected = []


def event(receiver, message, result=None):
    steps.append(r"\; " + receiver + " " + str(message))
    if result is not None:
        expected.append("RESULT: " + result)


event("idx", -5, "0 bass 100 8")
event("idx", 0, "0 bass 100 8")
event("idx", 0.7, "7 bass 100 8")
event("idx", 1, "10 hat snare")
event("idx", 1.5, "10 hat snare")
event("idx", 2.5, "bang")
event("idx", 3, "30 end 90 extra 5")
event("idx", "1e+30", "30 end 90 extra 5")
event("first", 1)
event("count", 2)
event("idx", 0.5, "list bass 100")
event("count", 4)
event("idx", 0.5)  # invalid slice: one diagnostic and silence
event("first", -1)
event("target", "symbol other")
event("idx", 0.4, wide)  # exercises heap output and the single-row case
event("first", 64)
event("count", 2)
event("idx", -1, "64 65")
event("first", 80)
event("count", 0)
event("idx", 3, "bang")
event("first", -1)
event("target", "symbol empty")
event("idx", 0, "bang")
event("target", "symbol missing")
event("idx", 0)
event("target", "symbol data")
event("data", "clear")
event("idx", 0, "bang")
# Replace the text in place with two numeric rows of different lengths.
# "list" restores a binbuf through [text fromlist] below.
event("replace", r"list 10 80 50 \\\; 20 40 50 99 \\\;")
event("idx", 0.7, "17 52 50")
event("first", 1.9)
event("count", 2.8)
event("idx", 0.25, "70 50")
event("first", -1)
event("idx", 1, "20 40 50 99")
event("pd", "quit")
patch += ["#X msg 10 230 " + " ".join(steps) + ";"]
patch += ["#X obj 10 280 r replace;", "#X obj 10 310 text fromlist data;"]
connections = [(11, 0, 12, 0), (3, 0, 4, 0), (4, 0, 5, 0), (6, 0, 4, 1),
               (7, 0, 4, 2), (8, 0, 4, 3), (9, 0, 10, 0)]
patch += ["#X connect %d %d %d %d;" % c for c in connections]
with tempfile.TemporaryDirectory() as tmp:
    path = Path(tmp) / "check.pd"
    path.write_text("\n".join(patch) + "\n")
    proc = subprocess.run(
        [os.environ.get("PD", "pd"), "-noprefs", "-nogui", "-stderr", "-noaudio",
         "-nomidi", "-batch", "-path", str(root), "-open", str(path)],
        stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, timeout=15)
lines = proc.stdout.splitlines()
actual = [line for line in lines if line.startswith("RESULT:")]
errors = [line for line in lines if line.startswith("error:")]
if proc.returncode or actual != expected or errors != [
        "error: textmorph: field count exceeds row width 4",
        "error: textmorph: no text named 'missing'"]:
    raise SystemExit(proc.stdout + "\nExpected results:\n" + "\n".join(expected))
print(f"Passed {len(expected)} output checks and two diagnostic checks.")

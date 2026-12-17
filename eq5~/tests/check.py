"""Run headless Pd against the locally built module, before CI staging."""
import math
import os
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]


def run(patch):
    with tempfile.TemporaryDirectory() as folder:
        path = Path(folder) / "check.pd"
        path.write_text(patch)
        result = subprocess.run(
            [os.environ.get("PD", "pd"), "-noprefs", "-nogui", "-stderr", "-noaudio",
             "-nomidi", "-batch", "-path", str(root), "-open", str(path)],
            text=True, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
            timeout=15, check=True)
        print(result.stdout)
        return result.stdout.splitlines()


smoke = (root / "tests/smoke.pd").read_text().replace("b4Lib/eq5~", "eq5~")
lines = run(smoke)
row = "1 hp 60 0 0.707107 0 peak 420 -6 1 1 peak 850 3 2 1 peak 350 -4 1 1 lp 14000 6 0.75"
assert "original: " + row in lines and "recall: " + row in lines
assert not any("error:" in line for line in lines)

# Read known DC values after the ramp, then bypass. A malformed preset
# changes band 1 and has a bad final type; it must be rejected atomically.
lines = run(r"""#N canvas 0 0 850 700 12;
#X obj 10 10 loadbang;
#X msg 10 40 \; pd dsp 1 \; ctl band 1 500 6 0.707 \; ctl 1 ls 80 -6 1 1 peak 250 0 1 1 peak 1000 0 1 1 peak 4000 0 1 1 hp 8000 0 1 \; ctl dump \; start bang;
#X obj 10 130 sig~ 0.25;
#X obj 150 130 sig~ -0.5;
#X obj 280 130 r ctl;
#X obj 10 190 eq5~ 2;
#X obj 10 440 snapshot~;
#X obj 210 440 snapshot~;
#X obj 10 475 print left;
#X obj 210 475 print right;
#X obj 480 475 print state;
#X obj 660 20 r start;
#X obj 660 60 delay 150;
#X obj 660 100 t b b b;
#X msg 710 160 bypass 1;
#X obj 660 210 delay 100;
#X obj 660 260 t b b;
#X msg 660 300 \; pd quit;
#X connect 0 0 1 0;
#X connect 2 0 5 0;
#X connect 3 0 5 1;
#X connect 4 0 5 0;
#X connect 5 0 6 0;
#X connect 5 1 7 0;
#X connect 5 2 10 0;
#X connect 6 0 8 0;
#X connect 7 0 9 0;
#X connect 11 0 12 0;
#X connect 12 0 13 0;
#X connect 13 2 6 0;
#X connect 13 2 7 0;
#X connect 13 1 14 0;
#X connect 14 0 5 0;
#X connect 13 0 15 0;
#X connect 15 0 16 0;
#X connect 16 1 6 0;
#X connect 16 1 7 0;
#X connect 16 0 17 0;
""")
assert any(line.startswith("state: 1 ls 500 6 0.707 ") for line in lines)
for channel, dry in [("left", 0.25), ("right", -0.5)]:
    wet, bypass = [float(line.split()[1]) for line in lines if line.startswith(channel + ":")]
    assert math.isclose(wet, dry * 10**0.3, rel_tol=1e-5)
    assert bypass == dry

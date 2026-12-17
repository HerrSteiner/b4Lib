"""Exercise the compiled Pd object using the b4Lib CI host."""
from math import isclose, log10
import os
from pathlib import Path
import subprocess
import tempfile


MODULE = Path(__file__).resolve().parents[1]


def run_patch(source, expected_errors=0):
    with tempfile.TemporaryDirectory() as work:
        patch = Path(work) / "check.pd"
        patch.write_text(source, encoding="utf-8")
        command = [
            os.environ.get("PD", "pd"), "-noprefs", "-nogui", "-stderr",
            "-noaudio", "-nomidi", "-batch", "-r", "48000",
            "-path", str(MODULE), "-open", str(patch),
        ]
        result = subprocess.run(command, text=True, stdout=subprocess.PIPE,
                                stderr=subprocess.STDOUT, timeout=15, check=True)
    lines = result.stdout.splitlines()
    errors = [line for line in lines if "error:" in line]
    if len(errors) != expected_errors or any("b4Lib/limiter~:" not in e for e in errors):
        raise AssertionError(result.stdout)
    if "couldn't create" in result.stdout or "connection failed" in result.stdout:
        raise AssertionError(result.stdout)
    return lines


def check_values(log, label, expected, repetitions=1):
    rows = [line.split()[1:] for line in log if line.startswith(label + ":")]
    assert len(rows) == repetitions, (label, log)
    for row in rows:
        assert len(row) == len(expected), (row, expected)
        for value, reference in zip(row, expected):
            assert isclose(float(value), reference, abs_tol=0.0001), (row, expected)


# Inspect startup state before any live edits. Both channel counts use the
# same six-number row, including when a mono object retains a link setting.
result = run_patch(r"""#N canvas 0 0 790 390 12;
#X obj 20 20 loadbang;
#X msg 20 50 \; startup dump \; pd quit;
#X obj 20 90 r startup;
#X obj 20 135 limiter~ 2 -1 -6;
#X obj 20 175 print partial;
#X obj 250 135 limiter~ 1 -2.5 -8 0.5 90 2 0;
#X obj 250 175 print mono;
#X obj 500 135 limiter~ 2 -1 -6 2 120 4 1;
#X obj 500 175 print stereo;
#X connect 0 0 1 0;
#X connect 2 0 3 0;
#X connect 2 0 5 0;
#X connect 2 0 7 0;
#X connect 3 4 4 0;
#X connect 5 2 6 0;
#X connect 7 4 8 0;
""")
check_values(result, "partial", [-1, -6, 0, 100, 0, 1])
check_values(result, "mono", [-2.5, -8, 0.5, 90, 2, 0])
check_values(result, "stereo", [-1, -6, 2, 120, 4, 1])


# The CI smoke test uses the installed namespace. Run the same patch here
# against the just-built file before CI stages the library.
smoke = (MODULE / "tests/smoke.pd").read_text().replace("b4Lib/limiter~", "limiter~")
for linked in (0, 1):
    result = run_patch(smoke.replace("lim-link 0", f"lim-link {linked}"))
    row = [-3, -6, 5, 80, 4, linked]
    check_values(result, "preset", row)
    check_values(result, "recalled", row)
    left = 10 ** (-3 / 20)
    right = -left / 8 if linked else -0.25 * 10 ** (3 / 20)
    reduction = -6 - 20 * log10(2)
    check_values(result, "leftAudio", [left])
    check_values(result, "rightAudio", [right])
    check_values(result, "leftGR", [reduction], 2)
    check_values(result, "rightGR", [reduction if linked else 0], 2)
    check_values(result, "monoGR", [0], 2)


# Capture an impulse at a DSP block boundary with a nonzero attack.
# An invalid last atom must leave every earlier parameter intact.
result = run_patch(r"""#N canvas 0 0 730 490 12;
#X obj 20 20 loadbang;
#X msg 20 50 \; control dump \; control ceiling 0 \; control threshold 0 \; control attack 25 \; control release 10 \; control softknee 0 \; control link 0 \; control -10 -20 1 5 2 3 \; control 0 0 1 bad 4 1 \; control 0 0 1 \; control dump \; impulse 63 -2 \; pd dsp 1 \; start bang;
#X obj 310 25 array define impulse 128;
#X obj 310 60 array define captured 128;
#X obj 310 100 r start;
#X obj 310 140 tabplay~ impulse;
#X obj 485 140 r control;
#X obj 310 180 limiter~ 1;
#X obj 310 225 tabwrite~ captured;
#X obj 490 225 print settings;
#X obj 310 270 delay 15;
#X obj 310 310 array get captured;
#X obj 310 350 print audio;
#X obj 310 390 delay 20;
#X msg 310 430 \; pd quit;
#X connect 0 0 1 0;
#X connect 4 0 5 0;
#X connect 4 0 8 0;
#X connect 4 0 10 0;
#X connect 4 0 13 0;
#X connect 5 0 7 0;
#X connect 6 0 7 0;
#X connect 7 0 8 0;
#X connect 7 2 9 0;
#X connect 10 0 11 0;
#X connect 11 0 12 0;
#X connect 13 0 14 0;
""", expected_errors=3)
settings = [line for line in result if line.startswith("settings:")]
assert settings == ["settings: -1 -1 0 100 0 1", "settings: 0 0 25 10 0 0"], result
check_values(result, "audio", [0] * 63 + [-1] + [0] * 64)
print("limiter~ Pd signal, meter, inlet and preset tests passed")

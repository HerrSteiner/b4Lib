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
    if len(errors) != expected_errors or any("b4Lib/compressor~:" not in e for e in errors):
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


# Drive all eleven float inlets. Store stereo settings in [text] and
# recall into mono, whose unpatched key must fall back to the main input.
smoke = (MODULE / "tests/smoke.pd").read_text().replace("b4Lib/compressor~", "compressor~")
result = run_patch(smoke)
row = [-20, 4, 4, 1, 80, 3, 1, 0, 1, 0, 50]
check_values(result, "stereoRow", row)
check_values(result, "monoRow", row)
gain = 0.5 + 0.5 * 10 ** ((3 - 15) / 20)
check_values(result, "leftAudio", [0.5 * gain])
check_values(result, "rightAudio", [-0.02 * gain])
for label, expected in [("monoGR", -0.75 * (20 + 20 * log10(0.5))),
                        ("leftGR", -15), ("rightGR", -15)]:
    readings = [float(line.split()[1]) for line in result if line.startswith(label + ":")]
    assert len(readings) == 7 and isclose(readings[-1], expected, abs_tol=0.0001), result

# A silent connected key is intentional. A disconnected key selects the
# program signal, even with sidechain enabled. Also exercise scalar R input.
result = run_patch(r"""#N canvas 0 0 930 520 12;
#X obj 25 25 loadbang;
#X msg 25 60 \; pd dsp 1;
#X obj 30 120 sig~ 1;
#X obj 155 120 sig~ 0;
#X obj 30 170 compressor~ 1 -20 2 0 1 50 0 0 0 1;
#X obj 335 170 compressor~ 2 -20 2 0 1 50 0 0 0 1;
#X obj 30 220 snapshot~;
#X obj 335 220 snapshot~;
#X obj 30 270 print silentKey;
#X obj 335 270 print fallback;
#X obj 30 325 delay 80;
#X obj 30 370 delay 90;
#X msg 30 415 \; pd quit;
#X obj 620 170 compressor~ 1 -20 2 0 1 50 0 0 0 0;
#X obj 620 220 snapshot~;
#X obj 620 270 print disabled;
#X connect 0 0 1 0;
#X connect 0 0 10 0;
#X connect 0 0 11 0;
#X connect 2 0 4 0;
#X connect 2 0 5 0;
#X connect 2 0 13 0;
#X connect 3 0 4 1;
#X connect 3 0 13 1;
#X connect 4 0 6 0;
#X connect 5 0 7 0;
#X connect 6 0 8 0;
#X connect 7 0 9 0;
#X connect 10 0 6 0;
#X connect 10 0 7 0;
#X connect 10 0 14 0;
#X connect 11 0 12 0;
#X connect 13 0 14 0;
#X connect 14 0 15 0;
""")
check_values(result, "silentKey", [1])
check_values(result, "fallback", [10 ** (-10 / 20)])
check_values(result, "disabled", [10 ** (-10 / 20)])

# Switch modes with DSP running and reject malformed rows atomically.
# Capture a neutral wet/dry impulse spanning a block boundary.
result = run_patch(r"""#N canvas 0 0 970 580 12;
#X obj 20 20 loadbang;
#X msg 20 55 \; ctl dump \; pulse 63 0.5 -0.25 \; pd dsp 1 \; play bang;
#X obj 20 120 array define pulse 128;
#X obj 20 150 array define recorded 128;
#X obj 20 190 r play;
#X obj 20 230 tabplay~ pulse;
#X obj 20 270 compressor~ 1 -18 1 6 10 100 0 1 90 0 1 50;
#X obj 20 310 tabwrite~ recorded;
#X obj 20 360 delay 20;
#X obj 20 400 array get recorded;
#X obj 20 440 print aligned;
#X obj 445 70 r ctl;
#X obj 445 110 compressor~;
#X obj 565 150 print settings;
#X obj 445 205 delay 50;
#X msg 445 245 \; ctl detection 1 \; ctl ratio 2.5 \; ctl schpf 120 \; ctl dump;
#X obj 445 320 delay 90;
#X msg 445 365 \; ctl -5 1 2 4 5 6 0.5 0 0 0 50 \; ctl -10 3 \; ctl -5 1 2 4 5 6 1 0 0 1 101 \; ctl dump \; pd quit;
#X obj 685 65 osc~ 1000;
#X connect 0 0 1 0;
#X connect 0 0 8 0;
#X connect 0 0 14 0;
#X connect 0 0 16 0;
#X connect 4 0 5 0;
#X connect 4 0 7 0;
#X connect 5 0 6 0;
#X connect 6 0 7 0;
#X connect 8 0 9 0;
#X connect 9 0 10 0;
#X connect 11 0 12 0;
#X connect 12 2 13 0;
#X connect 14 0 15 0;
#X connect 16 0 17 0;
#X connect 18 0 12 0;
""", expected_errors=3)
check_values(result, "aligned", [0] * 63 + [0.5, -0.25] + [0] * 63)
rows = [line for line in result if line.startswith("settings:")]
assert rows == ["settings: -18 4 6 10 100 0 0 0 0 1 100",
                "settings: -18 2.5 6 10 100 0 1 120 0 1 100",
                "settings: -18 2.5 6 10 100 0 1 120 0 1 100"], result
print("compressor~ Pd controls, meters, presets, sidechain and alignment passed")

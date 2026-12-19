"""Live Tk/Pd tests. Requires a graphical session (or Xvfb) and a built led."""
from pathlib import Path
import os
import shutil
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
with tempfile.TemporaryDirectory() as work:
    folder = Path(work) / "b4Lib"
    folder.mkdir()
    for name in ("led.pd_linux", "led.pd_darwin", "led.dll"):
        if (root / name).is_file():
            shutil.copyfile(root / name, folder / name)
    # Run instrumentation only inside this isolated test copy.
    (folder / "led.tcl").write_text((root / "led.tcl").read_text(encoding="utf-8")
                                    + "\n" + (root / "tests/widget.tcl").read_text(encoding="utf-8"),
                                    encoding="utf-8")
    patch = Path(work) / "gui-test.pd"
    patch.write_text(
        "#N canvas 55 65 550 380 12;\n"
        "#X obj 50 40 r b4-in;\n"
        "#X obj 50 100 b4Lib/led 0.5;\n"
        "#X obj 160 100 b4Lib/led 1049.5 32 up 100 1999 #ff00ff #00ff00 b4-shared;\n"
        "#X obj 240 100 b4Lib/led 0 25 down 2 -2 #0000ff #ff0000 b4-shared;\n"
        "#X obj 310 100 b4Lib/led 0 24 left 1 1 #342211 #ffffff b4-shared;\n"
        "#X obj 50 210 r b4-local;\n"
        "#X obj 50 250 s \\$0-led;\n"
        "#X obj 200 200 r b4-burst;\n"
        "#X obj 200 230 until;\n"
        "#X obj 200 260 f 0;\n"
        "#X obj 280 260 + 1;\n"
        "#X obj 200 290 mod 2;\n"
        "#X obj 200 320 s b4-in;\n"
        "#X connect 7 0 8 0;\n"
        "#X connect 8 0 9 0;\n"
        "#X connect 9 0 10 0;\n"
        "#X connect 10 0 9 1;\n"
        "#X connect 9 0 11 0;\n"
        "#X connect 11 0 12 0;\n"
        "#X connect 0 0 1 0;\n"
        "#X connect 5 0 6 0;\n", encoding="utf-8")
    cmd = [os.environ.get("PD", "pd"), "-noprefs", "-nrt", "-stderr", "-noaudio",
           "-nomidi", "-path", work, "-open", str(patch)]
    p = subprocess.run(cmd, cwd=work, stderr=subprocess.STDOUT, stdout=subprocess.PIPE,
                       timeout=20, text=True)
    print(p.stdout.strip())
    assert p.returncode == 0 and "LED-GUI-PASS" in p.stdout
    assert not any(term in p.stdout.lower() for term in
                   ("error:", "couldn't create", "can't load", "no such object", "led-gui-fail"))

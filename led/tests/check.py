"""Headless Pd regression. Set PD to the executable if it is outside PATH."""
from pathlib import Path
import os
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
options = "0.5 31 down 2 -2 #ff0088 #00aaff @24302d6c6564"
label = "Åben gate [1], $0-B; 35%".encode().hex()
family = "DejaVu Sans".encode().hex()
style = f"3 #223344 @{label} 12 -11 @{family} 15 #445566"
with tempfile.TemporaryDirectory() as work:
    src = Path(work) / "check.pd"
    src.write_text(
        "#N canvas 60 60 520 340 12;\n"
        "#X obj 25 25 loadbang;\n"
        "#X obj 25 105 t b b b;\n"
        "#X obj 30 180 led;\n"
        "#X obj 170 180 led 0.125;\n"
        "#X obj 310 180 led 0 20 square 1 1.00000012;\n"
        f"#X msg 170 125 _apply {options} \\, _resize 45 \\, -100;\n"
        "#X msg 86 135 0.8;\n"
        "#X obj 86 213 s \\$0-led;\n"
        "#X msg 25 255 \\; pd-check.pd savetofile result.pd . \\; pd quit;\n"
        f"#X obj 25 290 led 0 32 up 0 1 #112233 #ffffff empty {style};\n"
        "#X obj 125 290 led 0 20 square 0 1 #000000 #ff0000 empty 1;\n"
        "#X obj 210 290 led 0 20 circle 0 1 #000000 #ff0000 empty 0 #123456;\n"
        "#X connect 0 0 1 0;\n"
        "#X connect 1 2 5 0;\n"
        "#X connect 1 1 6 0;\n"
        "#X connect 1 0 8 0;\n"
        "#X connect 5 0 3 0;\n"
        "#X connect 6 0 7 0;\n",
        encoding="utf-8")
    cmd = [os.environ.get("PD", "pd"), "-noprefs", "-nogui", "-stderr",
           "-noaudio", "-nomidi", "-batch", "-path", str(root), "-open"]
    for run in range(2):
        patch = src
        if run:
            src.write_text(saved.replace(
                "#X connect 1 2 5 0;", ""), encoding="utf-8")
        log = subprocess.run(cmd + [str(patch)], cwd=work, stdout=subprocess.PIPE,
                             stderr=subprocess.STDOUT, text=True, timeout=15, check=True).stdout
        assert not any(term in log.lower() for term in
                       ("error:", "couldn't create", "can't load", "no such object")), log
        saved = (Path(work) / "result.pd").read_text(encoding="utf-8")
        assert "obj 30 180 led 0 20 circle 0 1 #000000 #ff0000 empty;" in saved, saved
        assert "obj 170 180 led " + options.replace("31 down", "45 down") + ";" in saved, saved
        assert "obj 310 180 led 0 20 square 1 1.000000" in saved, saved
        joined = " ".join(saved.split())
        assert f"obj 25 290 led 0 32 up 0 1 #112233 #ffffff empty {style};" in joined, saved
        assert "obj 125 290 led 0 20 square 0 1 #000000 #ff0000 empty 1;" in joined, saved
        assert "obj 210 290 led 0 20 circle 0 1 #000000 #ff0000 empty 0 #123456;" in joined, saved
    print("led: original format, range, resize, receive, label and outline save/reload passed")

"""Run with PD=/path/to/pd after building the external in this directory."""
from pathlib import Path
import os
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
options = "27 154 0 meter-test GR-R 9 -12 Pd 12 #333333 #181818 #c53434"
with tempfile.TemporaryDirectory() as work:
    src = Path(work) / "check.pd"
    src.write_text(
        "#N canvas 60 60 420 300 12;\n"
        "#X obj 25 25 loadbang;\n"
        "#X obj 30 130 grmeter;\n"
        "#X obj 200 130 grmeter 18 120 1 meter-test GR;\n"
        f"#X msg 25 65 \\; meter-test _apply {options} \\; meter-test -12 "
        "\\; pd-check.pd savetofile result.pd . \\; pd quit;\n"
        "#X connect 0 0 3 0;\n",
        encoding="utf-8")
    cmd = [os.environ.get("PD", "pd"), "-noprefs", "-nogui", "-stderr",
           "-noaudio", "-nomidi", "-batch", "-path", str(root), "-open", str(src)]
    log = subprocess.run(cmd, cwd=work, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                         text=True, timeout=15, check=True).stdout
    assert not any(term in log.lower() for term in ("error:", "couldn't create", "can't load")), log
    saved = (Path(work) / "result.pd").read_text(encoding="utf-8")
    assert "obj 200 130 grmeter " + options + ";" in saved, saved
    assert "obj 30 130 grmeter 18 120 1 empty empty 0 -10 Pd 12 #404040 #181818 #c53434;" in saved
    print("grmeter defaults, receive, properties and save passed")

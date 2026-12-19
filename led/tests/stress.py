"""Optional Linux/GCC stress check. Set PDINCLUDEDIR and PD before running."""
from pathlib import Path
import os
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
sdk = os.environ["PDINCLUDEDIR"]
with tempfile.TemporaryDirectory() as work:
    folder = Path(work)
    flags = ["gcc", "-O1", "-g", "-DPD", "-DPD_FLOATSIZE=32", "-std=gnu11",
             "-Wall", "-Wextra", "-Werror", "-fno-fast-math", "-fno-omit-frame-pointer",
             "-fsanitize=undefined,float-divide-by-zero,float-cast-overflow,address",
             "-fno-sanitize-recover=all", "-I", sdk, "-fPIC", "-shared"]
    for source in (root / "led.c", root / "tests/stress.c"):
        subprocess.run(flags + [source, "-o", folder / (source.stem + ".pd_linux"),
                                "-lm"], check=True)
    (folder / "led.tcl").write_bytes((root / "led.tcl").read_bytes())
    lines = ["#N canvas 65 65 720 640 12;", "#X obj 10 5 loadbang;",
             "#X obj 10 45 t b b b;", "#X obj 10 80 stress;",
             r"#X msg 60 80 \; pd-bank clear;", r"#X msg 220 80 \; pd quit;",
             "#N canvas 0 0 700 640 bank 0;"]
    endpoints = [(2, -2), (0, 0), (-3.4e38, 3.4e38), (100, 1999),
                 (-1e-36, 1e-36), (0, 1)]
    for i in range(512):
        a, b = endpoints[i % 6]
        shape = ["circle", "square", "up", "down", "right", "left"][i % 6]
        style = ["", " 2", " 0 #000000 @24302d6c6564",
                 " 3 #111111 @c38562656e2067617465 3 -8 Pd 11 #224466"][i % 4]
        lines.append(f"#X obj {i%32*20} {i//32*20} led 0 18 {shape} {a} {b} "
                     f"#7f23fe #ff0000 b4-stress{style};")
    lines += ["#X restore 120 140 pd bank;", "#X connect 0 0 1 0;",
              "#X connect 1 2 2 0;", "#X connect 1 1 3 0;", "#X connect 1 0 4 0;"]
    patch = folder / "test.pd"
    patch.write_text("\n".join(lines)+"\n", encoding="utf-8")
    preload = subprocess.check_output(["gcc", "-print-file-name=libasan.so"], text=True).strip()
    env = dict(os.environ, LD_PRELOAD=preload, ASAN_OPTIONS="detect_leaks=0:abort_on_error=1")
    cmd = [os.environ.get("PD", "pd"), "-nogui", "-batch", "-noprefs", "-noaudio",
           "-nomidi", "-path", work, "-stderr", "-open", str(patch)]
    p = subprocess.run(cmd, cwd=work, env=env, stdout=subprocess.PIPE,
                       stderr=subprocess.STDOUT, text=True, timeout=30)
    print(p.stdout.strip())
    assert p.returncode == 0 and "LED-STRESS-PASS" in p.stdout
    assert not any(term in p.stdout.lower() for term in
                   ("error:", "couldn't create", "can't load", "no such object"))

#!/usr/bin/env python3
"""Build the b4Lib modules with their own Makefiles and stage one Pd namespace.

This script runs on Linux or macOS with the corresponding toolchain installed.
It never downloads dependencies, touches prebuilt/ or publishes anything.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
TARGETS = {
    "linux-amd64": ("pd_linux", "gcc", [], ["ELF 64-bit", "x86-64"]),
    "linux-arm64": ("pd_linux", "aarch64-linux-gnu-gcc", ["PLATFORM=aarch64-linux-gnu"], ["ELF 64-bit", "aarch64"]),
    "linux-armv7": ("pd_linux", "arm-linux-gnueabihf-gcc", ["PLATFORM=arm-linux-gnueabihf"], ["ELF 32-bit", "ARM"]),
    "windows-amd64": ("dll", "x86_64-w64-mingw32-gcc", ["PLATFORM=x86_64-w64-mingw32"], ["PE32+", "x86-64"]),
    "macos-universal": ("pd_darwin", "clang", ["CC=clang", "CXX=clang++", "arch=x86_64 arm64", "cflags=-mmacosx-version-min=11.0"], []),
}
NATIVE = {"linux-amd64", "macos-universal"}


def run(cmd, **kwargs):
    print("+", " ".join(str(p) for p in cmd), flush=True)
    return subprocess.run([str(p) for p in cmd], check=True, **kwargs)


def output(cmd):
    return run(cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True).stdout.strip()


def require_file(path):
    if not path.is_file():
        raise RuntimeError(f"Missing required file: {path}")


def install_file(src, dest):
    if dest.exists():
        if src.read_bytes() == dest.read_bytes():
            return
        raise RuntimeError(f"Package file collision: {dest}")
    dest.parent.mkdir(parents=True, exist_ok=True)
    shutil.copy2(src, dest)


def merge_module(stage, dest, module):
    # pd-lib-builder installs <PDLIBDIR>/<lib.name>/... . Drop only that first
    # level: e.g. textmorph/textmorph.pd_linux and b4Lib/rhythm.pd_linux.
    libraries = sorted(p for p in stage.iterdir() if p.is_dir())
    if len(libraries) != 1:
        raise RuntimeError(f"Expected exactly one installed library for {module.name}: {libraries}")
    library = libraries[0]
    for src in sorted(library.rglob("*")):
        if src.is_file():
            relative = src.relative_to(library)
            if relative.as_posix().lower() in {"readme", "readme.md", "license", "license.txt", "license.md"}:
                relative = Path(f"{module.name}-{relative.name}")
            install_file(src, dest / relative)
    return library


def verify_binary(path, target):
    _, _, _, expected = TARGETS[target]
    description = output(["file", "-b", path])
    print(f"{path.name}: {description}")
    if any(s.lower() not in description.lower() for s in expected):
        raise RuntimeError(f"Wrong architecture: {path}: {description}")
    if target == "macos-universal":
        run(["lipo", "-verify_arch", "x86_64", "arm64", path])
    if target == "linux-armv7":
        header = output(["readelf", "-h", path])
        if "hard-float ABI" not in header:
            raise RuntimeError(f"Expected ARM hard-float ABI: {path}")
    return description


def smoke(pd, patch, search_path):
    cmd = [pd, "-noprefs", "-nogui", "-stderr", "-noaudio", "-nomidi", "-batch", "-path", search_path, "-open", patch]
    log = output_with_timeout(cmd)
    print(log)
    if any(x in log.lower() for x in ("couldn't create", "can't load", "could not load", "error:")):
        raise RuntimeError(f"Pd smoke test failed: {patch}")
    return log


def output_with_timeout(cmd):
    return run(cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, timeout=30).stdout


def native_tests(module, pd, target):
    if target not in NATIVE:
        return []
    tests = []
    if (module / "tests/test_core.c").is_file():
        # rhythm's Makefile provides a standalone algorithm test.
        run(["make", "-C", module, "test"])
        tests.append("C core")
    if (module / "tests/check.py").is_file():
        if not pd:
            raise RuntimeError("PD executable is required for tests/check.py")
        run(["python3", module / "tests/check.py"], env={**os.environ, "PD": pd})
        tests.append("Pd regression")
    return tests


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--target", required=True, choices=TARGETS)
    parser.add_argument("--output", type=Path, default=ROOT / "dist")
    args = parser.parse_args()
    target = args.target
    extension, compiler, flags, _ = TARGETS[target]
    sdk = Path(os.environ["PDINCLUDEDIR"]).resolve()
    require_file(sdk / "m_pd.h")
    fallback = Path(os.environ["PDLIBBUILDER_DIR"]).resolve()
    require_file(fallback / "Makefile.pdlibbuilder")
    makeflags = [f"PDINCLUDEDIR={sdk}", "floatsize=32", "optimization.flags=-O2", *flags]
    if target == "windows-amd64":
        bindir = Path(os.environ["PDBINDIR"]).resolve()
        require_file(bindir / "pd.dll")
        makeflags.append(f"PDBINDIR={bindir}")
    pd = os.environ.get("PD")
    if target in NATIVE and not pd:
        raise RuntimeError("Set PD to the native Pd executable for runtime tests")
    modules = sorted(p for p in ROOT.iterdir() if p.is_dir() and not p.name.startswith(".")
                     and p.name not in {"ci", "abstractions", "dist", "pd-lib-builder"}
                     and (p / "Makefile").is_file())
    if not modules:
        raise RuntimeError("No external modules found")
    dist = args.output.resolve()
    dest = dist / "b4Lib"
    # Refuse to overwrite an existing package; the workflow always has a fresh checkout.
    dest.mkdir(parents=True, exist_ok=False)
    report = {"target": target, "pd_float_bits": 32,
              "pd_version": os.environ.get("PD_VERSION", "local SDK"),
              "pd_header_sha256": hashlib.sha256((sdk / "m_pd.h").read_bytes()).hexdigest(),
              "git_commit": output(["git", "-C", ROOT, "rev-parse", "HEAD"]),
              "compiler": output([compiler, "--version"]), "modules": {}, "binaries": {}}
    if pd:
        report["runtime"] = output([pd, "-version"])
    with tempfile.TemporaryDirectory(prefix="b4lib-stage-") as tmp:
        for module in modules:
            print(f"::group::Build {module.name}")
            bundled = module / "pd-lib-builder/Makefile.pdlibbuilder"
            # Support Makefiles with hard-coded relative include (textmorph) and
            # variable include (rhythm). No source files are overwritten.
            if not bundled.is_file():
                local = module / "pd-lib-builder"
                if local.exists():
                    raise RuntimeError(f"Incomplete local builder: {local}")
                shutil.copytree(fallback, local, ignore=shutil.ignore_patterns(".git"))
            stage = Path(tmp) / module.name
            stage.mkdir()
            options = [*makeflags, f"PDLIBBUILDER_DIR={module / 'pd-lib-builder'}", f"PDLIBDIR={stage}"]
            run(["make", "-C", module, *options, "clean"])
            run(["make", "-C", module, *options, "-j2", "all"])
            tests = native_tests(module, pd, target)
            run(["make", "-C", module, *options, "install"])
            library = merge_module(stage, dest, module)
            binaries = sorted(library.rglob(f"*.{extension}"))
            if not binaries:
                raise RuntimeError(f"No .{extension} binaries installed by {module.name}")
            for binary in binaries:
                relative = binary.relative_to(library)
                report["binaries"][str(relative)] = verify_binary(dest / relative, target)
            report["modules"][module.name] = {"tests": tests,
                "builder_sha256": hashlib.sha256(bundled.read_bytes()).hexdigest(),
                "binaries": [str(b.relative_to(library)) for b in binaries]}
            print("::endgroup::")
    # Only checked-in abstraction files. Preserve any intentional subfolders
    # and supporting data. Exclude hidden files and generated binary files.
    tracked = run(["git", "-C", ROOT, "ls-files", "-z", "--", "abstractions/"], stdout=subprocess.PIPE).stdout
    for name in tracked.decode().split("\0"):
        if not name:
            continue
        src = ROOT / name
        relative = src.relative_to(ROOT / "abstractions")
        if any(part.startswith(".") for part in relative.parts) or src.suffix.lower() in {".o", ".dll", ".so", ".pd_linux", ".pd_darwin"}:
            continue
        if src.is_file():
            install_file(src, dest / relative)
    for name in ("LICENSE", "README.md"):
        if (ROOT / name).is_file():
            install_file(ROOT / name, dest / name)
    # Test the installed namespace (not a prebuilt folder) when supported.
    if target in NATIVE:
        for module in modules:
            patch = module / "tests/smoke.pd"
            if not patch.is_file():
                continue
            log = smoke(pd, patch, dist)
            if module.name == "rhythm":
                expected = ["cycle: bang", "step: 0", "event: 1", "step: 1", "step: 2", "event: 0.6", "step: 3", "event: 1", "step: 4", "cycle: bang", "step: 0", "event: 1"]
                actual = [line.strip() for line in log.splitlines() if line.startswith(("cycle:", "step:", "event:"))]
                if actual != expected:
                    raise RuntimeError(f"Unexpected rhythm smoke output: {actual!r}")
            report["modules"][module.name]["tests"].append("installed Pd smoke")
    (dest / "BUILD.json").write_text(json.dumps(report, indent=2) + "\n")
    print(json.dumps(report, indent=2))
    print(f"Package ready: {dest}")


if __name__ == "__main__":
    main()

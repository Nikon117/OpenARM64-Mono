# SPDX-License-Identifier: GPL-3.0-or-later
"""Build a small Android host and a Mono-backed Unity 2019 bridge. No game input."""

import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys

from signatures import compare_shapes

ROOT = Path(__file__).resolve().parents[1]
RUNTIME = ROOT / ".local/runtime"
BRIDGE = ROOT / "bridge"
EXAMPLE = ROOT / "examples/roundtrip"
PROFILE = ROOT / "profiles/unity-2019.4.41f2-arm64.txt"
ABI = {"arm64-v8a": ("aarch64-linux-android24", 183),
       "x86_64": ("x86_64-linux-android24", 62)}
MONO_LIBS = ("libmonobdwgc-2.0.so", "libMonoPosixHelper.so", "libMonoSupportW.so")


def require(path):
    if not path.is_file():
        raise SystemExit(f"Missing {path}")
    return path


def sha256(path):
    with path.open("rb") as source:
        return hashlib.file_digest(source, "sha256").hexdigest()


def check_elf(path, abi):
    # ELFCLASS64, ELFDATA2LSB, then e_machine from the file header.
    with require(path).open("rb") as stream:
        header = stream.read(20)
    if header[:6] != b"\x7fELF\x02\x01" or int.from_bytes(header[18:20], "little") != ABI[abi][1]:
        raise SystemExit(f"Expected a 64-bit {abi} ELF: {path}")


def symbols(nm, path):
    text = subprocess.check_output([nm, "-D", "--defined-only", path], text=True)
    return {line.split()[-1] for line in text.splitlines() if line.strip()}


def profile():
    items = require(PROFILE).read_text(encoding="ascii").splitlines()
    if not items or items != sorted(set(items)) or not all(
            re.fullmatch(r"il2cpp_[a-z0-9_]+", item) for item in items):
        raise SystemExit("Invalid interface profile. Expected sorted, unique il2cpp_* names.")
    return set(items)


def compare(label, expected, measured):
    if expected != measured:
        raise SystemExit(f"{label} differs from {PROFILE.name}\n"
                         f"missing: {sorted(expected - measured)}\n"
                         f"extra: {sorted(measured - expected)}")
    print(f"{label}: {len(measured)}/{len(expected)} names match")


def reference(nm, directory, expected):
    # This is a version-specific observation heuristic, not an ABI proof.
    player = directory / "libunity.so"
    stock = directory / "libil2cpp.so"
    for path in (player, stock):
        check_elf(path, "arm64-v8a")
    candidates = {s.decode("ascii") for s in re.findall(
        rb"\bil2cpp_[a-z0-9_]+(?=\x00)", player.read_bytes())}
    available = symbols(nm, stock)
    if not available.difference(expected):
        raise SystemExit("Supply the original Unity export, not the bridge.")
    compare("Unity ARM64 reference", expected, candidates & available)
    if candidates - available:
        raise SystemExit(f"Unresolved player strings: {sorted(candidates - available)}")
    return {"player_sha256": sha256(player), "stock_sha256": sha256(stock),
            "player_names": len(candidates), "stock_exports": len(available)}


def payload(editor):
    # Use the JIT class library that belongs to this editor, not an API stub.
    home = editor.resolve() / "Data/MonoBleedingEdge"
    mono = require(home / ("bin/mono.exe" if os.name == "nt" else "bin/mono"))
    compiler = require(home / "lib/mono/4.5/csc.exe")
    corlib = require(home / "lib/mono/unityjit/mscorlib.dll")
    assembly = ROOT / "out/managed/RoundTrip.dll"
    assembly.parent.mkdir(exist_ok=True, parents=True)
    subprocess.run([mono, compiler, "-nologo", "-noconfig", "-nostdlib+", "-deterministic+",
                    "-target:library", "-optimize+", "-platform:anycpu",
                    f"-reference:{corlib}", f"-out:{assembly}", "Payload.cs"],
                   check=True, cwd=EXAMPLE)
    return (require(assembly), corlib)


def build(abi, clang, nm, expected, managed, ref, editor):
    triple, machine = ABI[abi]
    headers = RUNTIME / "include/mono-2.0"
    require(headers / "mono/jit/jit.h")
    runtime = RUNTIME / abi
    for name in MONO_LIBS:
        check_elf(runtime / name, abi)

    out = ROOT / "out" / abi
    out.mkdir(exist_ok=True, parents=True)
    engine = out / "libil2cpp.so"
    host = out / "roundtrip"
    common = [clang, "--target=" + triple, "-std=gnu11", "-O2", "-Wall", "-Wextra", "-Werror",
              "-Wl,-z,defs,-z,max-page-size=16384,-z,relro,-z,now"]
    sources = sorted(BRIDGE.glob("*.c"))
    shapes = (compare_shapes(clang, editor, headers, sources, expected)
              if abi == "arm64-v8a" and editor else None)
    subprocess.run([*common, "-Wno-unused-parameter", "-fPIC", "-shared", f"-I{headers}",
                    *sources, f"-L{runtime}", "-lmonobdwgc-2.0", "-llog", "-ldl",
                    "-Wl,-soname,libil2cpp.so", f"-Wl,--version-script={BRIDGE / 'exports.map'}",
                    "-o", engine], check=True)
    check_elf(engine, abi)
    exported = symbols(nm, engine)
    compare(f"{abi} bridge", expected, exported)
    subprocess.run([*common, "-fPIE", "-pie", EXAMPLE / "host.c",
                    f"-L{out}", "-lil2cpp", f"-Wl,-rpath-link,{runtime}", "-o", host], check=True)
    check_elf(host, abi)

    for name in MONO_LIBS:
        shutil.copyfile(runtime / name, out / name)
    files = [engine, host, *(out / name for name in MONO_LIBS)]
    if managed:
        target = out / "data/Managed"
        target.mkdir(exist_ok=True, parents=True)
        extra = {p.name for p in target.iterdir()} - {p.name for p in managed}
        if extra:
            raise SystemExit(f"Unexpected inputs in {target}: {sorted(extra)}")
        for path in managed:
            files.append(target / path.name)
            shutil.copyfile(path, files[-1])
    report = {"abi": abi, "elf_machine": machine, "profile": PROFILE.name,
              "profile_sha256": sha256(PROFILE), "exports": sorted(exported),
              "arm64_ir_return_then_params": shapes,
              "arm64_reference": ref if abi == "arm64-v8a" else None,
              "sha256": {p.relative_to(out).as_posix(): sha256(p) for p in files}}
    (out / "coverage.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf8")
    print(f"{abi} output: {out}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--ndk", type=Path, default=os.environ.get("ANDROID_NDK_HOME"),
                        help="NDK 27.2.12479018 directory, defaults to ANDROID_NDK_HOME")
    parser.add_argument("--reference", type=Path, help="Optional original ARM64 Unity export pair")
    parser.add_argument("--editor", type=Path, help="Unity 2019.4.41f2 Editor folder for RoundTrip.dll")
    parser.add_argument("--with-control", action="store_true", help="Also build an Android x86-64 control")
    opt = parser.parse_args()
    if not opt.ndk:
        parser.error("Use --ndk or set ANDROID_NDK_HOME.")
    if sys.platform not in ("linux", "win32"):
        parser.error("Use x86-64 Linux or Windows.")
    host = "windows-x86_64" if os.name == "nt" else "linux-x86_64"
    suffix = ".exe" if os.name == "nt" else ""
    tools = opt.ndk.resolve() / "toolchains/llvm/prebuilt" / host / "bin"
    clang = require(tools / ("clang" + suffix))
    nm = require(tools / ("llvm-nm" + suffix))
    expected = profile()
    ref = reference(nm, opt.reference.resolve(), expected) if opt.reference else None
    managed = payload(opt.editor) if opt.editor else ()
    build("arm64-v8a", clang, nm, expected, managed, ref, opt.editor)
    if opt.with_control:
        build("x86_64", clang, nm, expected, managed, ref, opt.editor)
    if not managed:
        print("Native components only. Supply --editor to stage the managed example.")


if __name__ == "__main__":
    try:
        main()
    except subprocess.CalledProcessError as exc:
        raise SystemExit(f"{exc.cmd[0]} exited {exc.returncode}") from None

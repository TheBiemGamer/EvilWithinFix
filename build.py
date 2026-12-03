#!/usr/bin/env python3
"""Builds EvilWithinFix into dist/ with Zig, on Linux or Windows.

    python3 build.py [--zig PATH] [--version TEXT]

ZIG and VERSION in the environment work the same as the options.
"""

import argparse
import hashlib
import io
import os
import shutil
import subprocess
import sys
import urllib.request
import zipfile

ROOT = os.path.dirname(os.path.abspath(__file__))
UAL_VERSION = "v10.1.2"
SAFETYHOOK_VERSION = "v0.7.0"  # bundles Zydis v4.0.0
INIPP_COMMIT = "3f224f1eed7a67d5d7e5fc8cab72de02a056b966"

SAFETYHOOK_ZIP = (
    f"https://github.com/cursey/safetyhook/releases/download/{SAFETYHOOK_VERSION}/safetyhook-amalgamated-zydis.zip",
    "505d4c07ec1c5b94a17f3906ca86afbe1264e738d8becaa244866694c6200c2c",
)
INIPP_H = (
    f"https://raw.githubusercontent.com/mcmtroffaes/inipp/{INIPP_COMMIT}/inipp/inipp.h",
    "f8d34e624d3e5ddc600646414280f8750ae991c577536857ec4d8ce5792527a7",
)
UAL_ZIP = (
    f"https://github.com/ThirteenAG/Ultimate-ASI-Loader/releases/download/{UAL_VERSION}/Ultimate-ASI-Loader-NoPDB_x64.zip",
    "b0ba9ddb919ea41f206c3acfbb016264bfecbb4a1683a8c3529ce02eec330c9f",
)
# The release ships these libraries in binary form, so their licenses go with it, in one file.
NOTICES = [
    (f"Ultimate ASI Loader {UAL_VERSION} (dinput8.dll)", "https://github.com/ThirteenAG/Ultimate-ASI-Loader",
     f"https://raw.githubusercontent.com/ThirteenAG/Ultimate-ASI-Loader/{UAL_VERSION}/license",
     "ceca73c504e39084b0b80d2a437aea9988313d1915418d3c629c3e4a8313f5a1"),
    (f"safetyhook {SAFETYHOOK_VERSION}", "https://github.com/cursey/safetyhook",
     f"https://raw.githubusercontent.com/cursey/safetyhook/{SAFETYHOOK_VERSION}/LICENSE",
     "8d8291caf1cee26d23acf3eb67c9f9a2d58f1c681b16a4fbe8cbfb9e3c0b5a9b"),
    ("Zydis v4.0.0", "https://github.com/zyantific/zydis",
     "https://raw.githubusercontent.com/zyantific/zydis/v4.0.0/LICENSE",
     "1218751ea297d1559d768da22dfb95248d6b7c6fdcf3aedecd53a818694b6bf9"),
    ("inipp", "https://github.com/mcmtroffaes/inipp",
     f"https://raw.githubusercontent.com/mcmtroffaes/inipp/{INIPP_COMMIT}/LICENSE.txt",
     "32540340eec0419b8804fb62d41bfaa1eca42ba5860b88172561c8d9329c0d1d"),
]


def path(*parts):
    return os.path.join(ROOT, *parts)


def download(url, sha256):
    with urllib.request.urlopen(url) as r:
        data = r.read()
    got = hashlib.sha256(data).hexdigest()
    if got != sha256:
        sys.exit(f"{url}: sha256 {got}, expected {sha256}")
    return data


def write_file(file, data):
    """Writes under a temporary name first, so an interrupted build leaves no partial file behind."""
    os.makedirs(os.path.dirname(file), exist_ok=True)
    with open(file + ".part", "wb") as f:
        f.write(data)
    os.replace(file + ".part", file)


def cached(file, url, sha256):
    """Returns the file's bytes, downloading it again if it is missing or does not match its hash."""
    if os.path.isfile(file):
        with open(file, "rb") as f:
            data = f.read()
        if hashlib.sha256(data).hexdigest() == sha256:
            return data
    data = download(url, sha256)
    write_file(file, data)
    return data


def fetch_sources():
    if not os.path.isfile(path("external", "safetyhook", "safetyhook.cpp")):
        target, part = path("external", "safetyhook"), path("external", "safetyhook.part")
        shutil.rmtree(part, ignore_errors=True)
        zipfile.ZipFile(io.BytesIO(download(*SAFETYHOOK_ZIP))).extractall(part)
        shutil.rmtree(target, ignore_errors=True)
        os.replace(part, target)
    cached(path("external", "inipp", "inipp.h"), *INIPP_H)


def git_version():
    try:
        out = subprocess.run(["git", "describe", "--tags", "--always", "--dirty"], cwd=ROOT,
                             capture_output=True, text=True, check=True)
        return out.stdout.strip()
    except (OSError, subprocess.CalledProcessError):
        return "dev"


# Our code must build without warnings; the third-party code is compiled apart so its warnings do not count.
WARNINGS = ["-Wall", "-Wextra", "-Werror"]
INCLUDES = ["-isystem", "external/safetyhook", "-isystem", "external/inipp"]


def library_objects(zig):
    """safetyhook and Zydis (C), compiled once into build/."""
    flags = ["-target", "x86_64-windows-gnu", "-O2", "-ffunction-sections", "-fdata-sections", "-Iexternal/safetyhook"]
    if not os.path.isfile(path("build", "zydis.o")):
        subprocess.run([zig, "cc", *flags, "-c", "-o", "build/zydis.o", "external/safetyhook/Zydis.c"],
                       cwd=ROOT, check=True)
    if not os.path.isfile(path("build", "safetyhook.o")):
        subprocess.run([zig, "c++", *flags, "-std=c++23", "-c", "-o", "build/safetyhook.o",
                        "external/safetyhook/safetyhook.cpp"], cwd=ROOT, check=True)
    return ["build/safetyhook.o", "build/zydis.o"]


# The .def file exports only DllMain; with no export listed, MinGW exports every symbol and keeps unused Zydis code.
def compile_dll(zig, version, out="dist/EvilWithinFix.asi"):
    sources = sorted("src/" + f for f in os.listdir(path("src")) if f.endswith(".cpp"))
    subprocess.run([zig, "c++", "-target", "x86_64-windows-gnu", "-shared", "-O2", "-s", "-ffunction-sections",
                    "-fdata-sections", "-Wl,--gc-sections", f'-DEWF_VERSION="{version}"', "-std=c++23",
                    *WARNINGS, *INCLUDES, "-o", out, *sources, "src/EvilWithinFix.def", *library_objects(zig), "-luser32"],
                   cwd=ROOT, check=True)
    folder = os.path.dirname(path(out))
    for f in os.listdir(folder):
        if f.endswith((".lib", ".pdb")):
            os.remove(os.path.join(folder, f))


def fetch_loader(out="dist/dinput8.dll"):
    """Ultimate ASI Loader, which the game loads as dinput8.dll and which then loads the asi."""
    with zipfile.ZipFile(io.BytesIO(cached(path("build", f"ual-{UAL_VERSION}.zip"), *UAL_ZIP))) as z:
        write_file(path(out), z.read("dinput8.dll"))


def write_notices():
    out = "EvilWithinFix includes the following third-party software.\n\n"
    for name, home, url, sha256 in NOTICES:
        text = cached(path("build", "licenses", name + ".txt"), url, sha256).decode()
        out += f"{name}\n{home}\n\n{text}\n\n"
    with open(path("dist", "THIRD-PARTY-NOTICES.txt"), "w", encoding="utf-8", newline="\n") as f:
        f.write(out)


def find_zig():
    return os.environ.get("ZIG") or shutil.which("zig")


def main():
    ap = argparse.ArgumentParser(description="Build EvilWithinFix into dist/.")
    ap.add_argument("--zig", default=find_zig(), help="path to zig (default: $ZIG, else zig on PATH)")
    ap.add_argument("--version", default=os.environ.get("VERSION") or git_version(),
                    help="version text in the log (default: $VERSION, else git describe)")
    args = ap.parse_args()
    if not args.zig:
        sys.exit("zig not found: put it on PATH or pass --zig")

    os.makedirs(path("dist"), exist_ok=True)
    os.makedirs(path("build"), exist_ok=True)
    fetch_sources()
    # Versions 1.3.x built the whole fix as winmm.dll.
    if os.path.exists(path("dist", "winmm.dll")):
        os.remove(path("dist", "winmm.dll"))
    compile_dll(args.zig, args.version)
    fetch_loader()
    for f in ("EvilWithinFix.ini", "LICENSE"):
        shutil.copyfile(path(f), path("dist", f))
    write_notices()
    for f in sorted(os.listdir(path("dist"))):
        print(f"{os.path.getsize(path('dist', f)):>9}  dist/{f}")


if __name__ == "__main__":
    main()

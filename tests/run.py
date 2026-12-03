#!/usr/bin/env python3
"""Builds the tests and runs them, under Wine when not on Windows.

    python3 tests/run.py [--zig PATH] [--game EXE] [--wine PATH]

--game is a copy of EvilWithin.exe with its code decrypted (Steamless). Without it the
pattern tests are skipped. The Wine prefix is build/wine, or EWF_WINEPREFIX if set.
"""

import argparse
import os
import re
import shutil
import struct
import subprocess
import sys

TESTS = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(TESTS)
sys.path.insert(0, ROOT)
import build  # noqa: E402

TEST_INI = """[Display]
Borderless=1
[Ultrawide]
Width=3440
Height=1440
[Camera]
CameraSway=0.25
[FOV]
Scale=1.1
[Tweaks]
Console=1
Anisotropy=
[Console]
ExtraArgs=+test_arg 1
"""

failures = []


def check(ok, what):
    print(f"{'ok  ' if ok else 'FAIL'}  {what}")
    if not ok:
        failures.append(what)


def compile_test(zig, name, out=None, libs=("-luser32",)):
    out = out or f"build/tests/{name}.exe"
    subprocess.run([zig, "c++", "-target", "x86_64-windows-gnu", "-O2", "-std=c++23", *build.WARNINGS, *build.INCLUDES,
                    "-o", out, f"tests/{name}.cpp", *build.library_objects(zig), *libs], cwd=ROOT, check=True)
    return os.path.join(ROOT, out)


def run_exe(wine, exe, *args, overrides=""):
    cmd = [exe, *args] if wine is None else [wine, exe, *args]
    # A prefix of its own leaves ~/.wine alone; no Mono or Gecko, so a new prefix shows no install dialogs.
    env = dict(os.environ, WINEDEBUG="-all", WINEDLLOVERRIDES="mscoree,mshtml=" + overrides,
               WINEPREFIX=os.environ.get("EWF_WINEPREFIX", os.path.join(ROOT, "build", "wine")))
    print(f"\n{os.path.basename(exe)}", flush=True)
    result = subprocess.run(cmd, cwd=ROOT, env=env)
    check(result.returncode == 0, f"{os.path.basename(exe)} passes")


def exported_names(dll):
    """The names in a PE file's export table."""
    with open(dll, "rb") as f:
        data = f.read()
    pe = struct.unpack_from("<I", data, 0x3C)[0]
    sections = struct.unpack_from("<H", data, pe + 6)[0]
    opt_size = struct.unpack_from("<H", data, pe + 20)[0]
    opt = pe + 24
    export_rva = struct.unpack_from("<I", data, opt + 112)[0]  # data directory 0 of a PE32+ header
    if not export_rva:
        return []
    table = [struct.unpack_from("<IIII", data, opt + opt_size + 40 * i + 8) for i in range(sections)]

    def offset(rva):
        for size, va, raw_size, raw in table:
            if va <= rva < va + max(size, raw_size):
                return raw + rva - va
        raise ValueError(f"rva {rva:#x} is in no section")

    exp = offset(export_rva)
    count = struct.unpack_from("<I", data, exp + 24)[0]  # NumberOfNames
    names_rva = struct.unpack_from("<I", data, exp + 32)[0]  # AddressOfNames
    names = []
    for i in range(count):
        name_at = offset(struct.unpack_from("<I", data, offset(names_rva) + 4 * i)[0])
        names.append(data[name_at:data.index(b"\0", name_at)].decode())
    return names


def read_ini(file):
    values, section = {}, None
    with open(file, encoding="utf-8") as f:
        for line in f:
            line = line.strip()
            if line.startswith("[") and line.endswith("]"):
                section = line[1:-1]
            elif "=" in line and not line.startswith(";"):
                key, value = line.split("=", 1)
                values[(section, key.strip())] = value.strip()
    return values


def same(a, b):
    a, b = a.lower(), b.lower()
    try:
        return float(a) == float(b)
    except ValueError:
        return {"true": "1", "false": "0"}.get(a, a) == {"true": "1", "false": "0"}.get(b, b)


def check_docs():
    """The defaults in the code, the shipped ini and the README table agree."""
    with open(os.path.join(ROOT, "src", "config.cpp"), encoding="utf-8") as f:
        source = f.read()
    code = {(s, k): v.rstrip("f") for s, k, v in
            re.findall(r'Ini(?:Bool|Float)\(s\["(\w+)"\], "(\w+)", ([^)]+)\)', source)}
    code_keys = set(code) | set(re.findall(r'IniStr\(s\["(\w+)"\], "(\w+)"\)', source))
    code_keys |= {("Tweaks", k) for k in re.findall(r'\{"(\w+)", L"\w+"\}', source)}
    ini = read_ini(os.path.join(ROOT, "EvilWithinFix.ini"))
    readme = {}
    with open(os.path.join(ROOT, "README.md"), encoding="utf-8") as f:
        # Rows such as: | `[Ultrawide] Width`, `Height` | `0` | ... |
        for section, keys, default in re.findall(r"^\| `\[(\w+)\] ([^|]+) \|([^|]*)\|", f.read(), re.M):
            default = default.strip().strip("`")
            for key in re.findall(r"(\w+)`", keys):
                readme[(section, key)] = "" if default == "empty" else default
    check(code_keys == set(ini), f"docs: the code and the ini have the same settings (differ: {sorted(code_keys ^ set(ini))})")
    documented = set(ini) - {("General", "Log")}
    check(set(readme) == documented, f"docs: the README lists every setting (differ: {sorted(set(readme) ^ documented)})")
    for key, value in code.items():
        check(key in ini and same(ini[key], value), f"docs: the ini ships {key[0]}.{key[1]} = {value}, as the code")
        if key != ("General", "Log"):
            check(key in readme and same(readme[key], value), f"docs: the README lists {key[0]}.{key[1]} = {value}")
    for key, value in ini.items():
        if key[0] in ("Tweaks", "Console"):
            check(readme.get(key) == value, f"docs: the README lists {key[0]}.{key[1]} = {value!r}, as the ini")


def main():
    ap = argparse.ArgumentParser(description="Build and run the EvilWithinFix tests.")
    ap.add_argument("--zig", default=build.find_zig(), help="path to zig (default: $ZIG, else zig on PATH)")
    ap.add_argument("--game", help="decrypted EvilWithin.exe for the pattern tests")
    ap.add_argument("--wine", default=None if os.name == "nt" else shutil.which("wine"), help="path to wine")
    args = ap.parse_args()
    if not args.zig:
        sys.exit("zig not found: put it on PATH or pass --zig")
    if os.name != "nt" and not args.wine:
        sys.exit("wine not found: the tests are Windows programs; pass --wine")

    folders = {name: os.path.join("build", "tests", name) for name in ("load", "static", "guard")}
    for folder in folders.values():
        # A file left by an earlier run, such as a winmm.dll from 1.3, would change what the tests load.
        shutil.rmtree(os.path.join(ROOT, folder), ignore_errors=True)
        os.makedirs(os.path.join(ROOT, folder))
        with open(os.path.join(ROOT, folder, "EvilWithinFix.ini"), "w", newline="\r\n") as f:
            f.write(TEST_INI)
    build.fetch_sources()
    print("building", flush=True)
    asi = os.path.join(folders["load"], "EvilWithinFix.asi")
    build.compile_dll(args.zig, "test", asi)
    # The loader can load an asi from scripts\, while the old winmm.dll sits next to the exe.
    guard_asi = os.path.join(ROOT, folders["guard"], "scripts")
    os.makedirs(guard_asi)
    shutil.copyfile(os.path.join(ROOT, asi), os.path.join(ROOT, folders["static"], "EvilWithinFix.asi"))
    shutil.copyfile(os.path.join(ROOT, asi), os.path.join(guard_asi, "EvilWithinFix.asi"))
    shutil.copyfile(os.path.join(ROOT, folders["guard"], "EvilWithinFix.ini"), os.path.join(guard_asi, "EvilWithinFix.ini"))
    build.fetch_loader(os.path.join(folders["static"], "dinput8.dll"))
    mod_test = compile_test(args.zig, "mod_test")
    # The fix looks for an old winmm.dll next to the exe, so these tests sit next to theirs.
    load_test = compile_test(args.zig, "load_test", os.path.join(folders["load"], "load_test.exe"))
    # Next to the ASI loader, so its dinput8 import starts the loader the way the game's does.
    static_test = compile_test(args.zig, "static_test", os.path.join(folders["static"], "static_test.exe"),
                               ("-ldinput8", "-ldxguid"))
    guard_test = compile_test(args.zig, "guard_test", os.path.join(folders["guard"], "guard_test.exe"))
    for folder, define in (("guard", "-DOLD_FIX"), ("load", "-DLOADER")):
        subprocess.run([args.zig, "c++", "-target", "x86_64-windows-gnu", "-shared", "-O2", define, "-o",
                        os.path.join(folders[folder], "winmm.dll"), "tests/old_winmm.cpp"], cwd=ROOT, check=True)

    print("\nchecks", flush=True)
    names = exported_names(os.path.join(ROOT, asi))
    check(names == ["DllMain"], f"exports: only DllMain (got {names[:5]})")
    check_docs()

    run_exe(args.wine, mod_test, *(["--game", os.path.abspath(args.game)] if args.game else []))
    run_exe(args.wine, load_test, folders["load"])
    run_exe(args.wine, static_test, overrides=";dinput8=n,b")
    run_exe(args.wine, guard_test)

    print(f"\n{'all tests passed' if not failures else f'{len(failures)} failed: ' + '; '.join(failures)}")
    sys.exit(1 if failures else 0)


if __name__ == "__main__":
    main()

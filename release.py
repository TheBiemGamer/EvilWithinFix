#!/usr/bin/env python3
"""Builds a release and uploads it to GitHub as a draft.

    python3 release.py 1.5.0

The first run writes dist/release-notes-v1.5.0.md from the template below and stops. Fill it in, then run
the same command again: it builds from a clean, up-to-date main, zips the release files and creates a draft
release with them. Check the draft on GitHub and publish it there; GitHub creates the tag on publish.
Needs git, gh (logged in) and what build.py needs.

The notes follow one format, so the releases also serve as the changelog:
- One line that says which game version the fix is for.
- One bullet per change: a bold sentence that names the change, then what the player gets and which
  setting controls it. Credit a contributor with the pull request number, as "Thanks to name (#6)."
- "To update:" with numbered steps, also when there is only one.
- A last line that says whether the old ini keeps working.
"""

import argparse
import os
import re
import subprocess
import sys
import zipfile

ROOT = os.path.dirname(os.path.abspath(__file__))
FILES = ["dinput8.dll", "EvilWithinFix.asi", "EvilWithinFix.ini", "LICENSE", "THIRD-PARTY-NOTICES.txt"]
TEMPLATE = """For the Steam version of The Evil Within.

- **<The change, in a few words>.** <What the player gets, and the setting that controls it.>

**To update:**
1. Replace `EvilWithinFix.asi` in the game folder.

Your ini keeps working.
"""


def run(*cmd, check=True):
    return subprocess.run(cmd, cwd=ROOT, capture_output=True, text=True, check=check).stdout.strip()


def check_repo(tag):
    run("git", "fetch", "--quiet", "origin")
    if run("git", "branch", "--show-current") != "main":
        sys.exit("Check out main first.")
    if run("git", "status", "--porcelain"):
        sys.exit("The working tree has changes; commit or remove them first.")
    if run("git", "rev-parse", "HEAD") != run("git", "rev-parse", "origin/main"):
        sys.exit("main differs from origin/main; pull or push first.")
    if run("git", "ls-remote", "--tags", "origin", f"refs/tags/{tag}") or run("git", "tag", "--list", tag):
        sys.exit(f"The tag {tag} already exists.")
    if subprocess.run(["gh", "release", "view", tag], cwd=ROOT, capture_output=True).returncode == 0:
        sys.exit(f"A release {tag} already exists on GitHub, maybe as a draft.")


def check_notes(notes):
    text = open(notes, encoding="utf-8").read()
    if re.search(r"<[^>\n]+>", text):
        sys.exit(f"{notes} still has template text in <angle brackets>.")
    if not re.search(r"^\*\*To update:\*\*\n1\. ", text, re.M):
        sys.exit(f"{notes} needs \"**To update:**\" followed by numbered steps.")


def main():
    ap = argparse.ArgumentParser(description="Build a release and upload it to GitHub as a draft.")
    ap.add_argument("version", help="version number, such as 1.5.0")
    version = ap.parse_args().version.removeprefix("v")
    if not re.fullmatch(r"\d+\.\d+\.\d+", version):
        sys.exit(f"{version}: use three numbers, such as 1.5.0")
    tag = "v" + version

    os.makedirs(os.path.join(ROOT, "dist"), exist_ok=True)
    notes = os.path.join(ROOT, "dist", f"release-notes-{tag}.md")
    if not os.path.isfile(notes):
        with open(notes, "w", encoding="utf-8", newline="\n") as f:
            f.write(TEMPLATE)
        sys.exit(f"Wrote {notes}. Fill it in, then run this command again.")
    check_notes(notes)
    check_repo(tag)

    subprocess.run([sys.executable, os.path.join(ROOT, "build.py"), "--version", tag], cwd=ROOT, check=True)
    archive = os.path.join(ROOT, "dist", f"EvilWithinFix-{tag}.zip")
    with zipfile.ZipFile(archive, "w", zipfile.ZIP_DEFLATED) as z:
        for f in FILES:
            z.write(os.path.join(ROOT, "dist", f), f)
    url = run("gh", "release", "create", tag, archive, "--draft", "--target", run("git", "rev-parse", "HEAD"),
              "--title", f"EvilWithinFix {tag}", "--notes-file", notes)
    print(f"Draft release: {url}\nCheck it, then publish it on GitHub.")


if __name__ == "__main__":
    main()

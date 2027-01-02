#!/usr/bin/env python3
"""The original project's names mapped to QRQ-Delta's, and the import of its later changes.

QRQ-Delta started as a fork of Data2G and uses its own names inside the code
too. A change made there touches files and lines that are named differently
here, so a plain `git merge` of it conflicts nearly everywhere. This tool
renames both of their trees, the one we last merged and the new one, and
merges the difference between those two:

    git remote add upstream <their repository>; git fetch upstream
    tools/upstream_names.py merge upstream/master

`merge` needs a clean checkout. It makes one commit with their commit as its
second parent, so the next import starts where this one ended. On conflicts it
leaves the usual markers, as `git merge` does; fix them and commit.

    tools/upstream_names.py rename

renames the checked-out tree's tracked files in place, which is how the names
were first changed.

What other programs or stations see keeps its old name (KEEP): the bytes that
seed what goes on air, the host port's VERSION reply and DATA2G command, and
test vectors. So do credits, links to other repositories, licenses and
third-party code.
"""
from __future__ import annotations

import argparse
import re
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent

# Files left alone, whole (repository-relative prefixes).
SKIP = ("LICENSE", "docs/id-card/", "native/third_party/", "tools/upstream_names.py", "tests/test_upstream_names.py")

# Text left alone wherever it appears.
KEEP = [
    r'b?"data2g single-carrier header"',  # seeds the single-carrier header code, which is on the air
    r"(?<![\w-])DATA2G(?![\w-])",  # the host command "DATA2G ON"
    r'VERSION = f"Data2G ',  # the host port's reply (data2g/host.py)
    r'VERSION = "Data2G ',  # the same (native host.hpp)
    r'"VERSION Data2G ',  # the same (native test_host.cpp)
    r'"Data2G 1\.0"',  # the protocol spec's test vector
    r"\[Data2G\]\(https?://[^)]*\)",  # credits
    r'"https://github\.com/arodland/Data2G\\?">Data2G</a>',
    r"\{https?://github\.com/arodland/Data2G\}\{Data2G\}",
    r"(?:arodland|finitor)/Data2G",  # other people's repositories
    r"/home/\w+/code/Data2G",
]

HF_PROGRAM = r"(?:host|web|gui|portable)(?![a-z])"
ID = "io.github.korniza.qrqdelta"  # the HF app adds ".hf": the FM app has the plain one

# In order; the first match at a place wins.
RULES = [
    # Java's package, and the app ids (a class or an action follows the package).
    (r"org\.cleverdomain\.data2g(?=\.(?:[A-Z]))", ID),
    (r"(?<=package )org\.cleverdomain\.data2g", ID),
    (r"org/cleverdomain/data2g", ID.replace(".", "/")),
    (r"org_cleverdomain_data2g", ID.replace(".", "_")),
    (r"org\.cleverdomain\.data2g", ID + ".hf"),
    # Programs, packages and files: HF's say so, the development tools serve both.
    (r"data2g-1\.1-protocol-spec", "qrq-delta-1.1-protocol-spec"),
    (r"data2g-(?=" + HF_PROGRAM + ")", "qrq-delta-hf-"),
    (r"data2g-(?=[\d$*.]|\\d)", "qrq-delta-hf-"),
    (r"data2g(?=\.(?:rc|entitlements)\b)", "qrq-delta"),
    (r"data2g(?=\.(?:conf|svg|ico|icns|desktop)\b)", "qrq-delta-hf"),
    (r"data2g-", "qrq-delta-"),
    # Names in code.
    (r"data2g", "qrqdelta"),
    (r"DATA2G", "QRQDELTA"),
    # The Android app's QML module: an identifier, so no hyphen.
    (r'(?<=^import )Data2G|(?<=/qt/qml/)Data2G|(?<=\bURI )Data2G|(?<=loadFromModule\(")Data2G', "QRQDelta"),
    # The name in text, and HF's folders.
    (r"Data2G(?=\.[aA]pp)", "QRQ-Delta-HF"),
    (r"(?<=[/\\])Data2G(?![\w-])|Data2G(?=[/\\](?!n))", "QRQ-Delta HF"),
    (r"Data2G", "QRQ-Delta"),
]

# Where the bare name is the HF package's folder or its launcher, not the Python module.
PACKAGING = ("native/packaging/", "tools/package_app.sh", "tools/make_installer.sh", "tools/sign.sh",
             "tools/qrq_delta_stage.sh", ".github/workflows/native-build.yml", "docs/user-guide.md")
PACKAGE = re.compile(r"(?<!cleverdomain\.)data2g(?![\w.-])")

TEXT = re.compile("|".join([f"(?P<keep>{'|'.join(KEEP)})"] + [f"(?P<r{i}>{p})" for i, (p, _) in enumerate(RULES)]), re.MULTILINE)


def rename_text(s: str) -> str:
    """`s` with the original project's names replaced, all but KEEP."""
    return TEXT.sub(lambda m: m.group() if m.lastgroup == "keep" else RULES[int(m.lastgroup[1:])][1], s)


def rename_path(path: str) -> str:
    """A repository-relative path, renamed by the same rules."""
    return path if path.startswith(SKIP) else rename_text(path)


def rename_bytes(path: str, data: bytes) -> bytes:
    """A file's contents: text renamed, binary files and SKIP as they are."""
    if path.startswith(SKIP) or b"\0" in data:
        return data
    try:
        text = data.decode()
        if path.startswith(PACKAGING):
            text = PACKAGE.sub("qrq-delta-hf", text)
        return rename_text(text).encode()
    except UnicodeDecodeError:
        return data


def git(*args: str, cwd: Path = ROOT, **kw) -> str:
    return subprocess.run(["git", *args], cwd=cwd, check=True, stdout=subprocess.PIPE, text=True, **kw).stdout.strip()


def rename_checkout(root: Path) -> int:
    """Rename every tracked file of the checkout at `root` in place; returns how many changed."""
    changed = 0
    for path in git("ls-files", "-z", cwd=root).split("\0"):
        src = root / path
        if not path or src.is_symlink() or not src.is_file():
            continue
        data = src.read_bytes()
        new, to = rename_bytes(path, data), root / rename_path(path)
        if new == data and to == src:
            continue
        changed += 1
        if to != src:
            if to.exists():
                raise SystemExit(f"{path}: {to.relative_to(root)} exists already")
            to.parent.mkdir(parents=True, exist_ok=True)
            src.rename(to)
            for parent in src.parents:
                if parent == root or any(parent.iterdir()):
                    break
                parent.rmdir()
        if new != data:
            to.write_bytes(new)
    return changed


def renamed_commit(rev: str) -> str:
    """A commit holding `rev`'s tree renamed, without parents and on no branch."""
    with tempfile.TemporaryDirectory() as tmp:
        tree = Path(tmp) / "tree"
        git("worktree", "add", "--quiet", "--detach", str(tree), rev)
        try:
            rename_checkout(tree)
            git("add", "--all", "--force", cwd=tree)
            return git("commit-tree", "-m", f"{rev} renamed", git("write-tree", cwd=tree), cwd=tree)
        finally:
            git("worktree", "remove", "--force", str(tree))


def merge(rev: str) -> int:
    """Merge `rev` of the original project into the checkout, under our names."""
    if git("status", "--porcelain", "--untracked-files=no"):
        raise SystemExit("commit or stash your changes first")
    theirs = git("rev-parse", "--verify", f"{rev}^{{commit}}")
    base = git("merge-base", "HEAD", theirs)
    if base == theirs:
        print(f"{rev} is merged already")
        return 0
    old, new = renamed_commit(base), renamed_commit(theirs)
    # A commit with our tree and the renamed base as its parent: git then merges against that base.
    ours = git("commit-tree", "-p", old, "-m", "ours", "HEAD^{tree}")
    theirs_here = git("commit-tree", "-p", old, "-m", rev, f"{new}^{{tree}}")
    done = subprocess.run(["git", "merge-tree", "--write-tree", "--name-only", "--messages", ours, theirs_here],
                          cwd=ROOT, stdout=subprocess.PIPE, text=True)
    if done.returncode > 1:
        raise SystemExit(f"git merge-tree failed: {done.stdout}")
    tree = done.stdout.split("\n", 1)[0]
    git("read-tree", "-m", "-u", "HEAD", tree)
    state = Path(git("rev-parse", "--absolute-git-dir"))  # a merge in progress, as `git merge` leaves it
    (state / "MERGE_HEAD").write_bytes(f"{theirs}\n".encode())  # bytes: git reads no CRLF; newer gits refuse `update-ref` here
    (state / "MERGE_MSG").write_bytes(f"Merge {rev} of the original project, under our names\n".encode())
    if done.returncode:
        print(done.stdout.split("\n", 1)[1])
        print("Conflicts: fix the marked files, `git add` them and `git commit`.")
        return 1
    print(git("commit", "--no-edit"))
    return 0


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    sub = ap.add_subparsers(dest="cmd", required=True)
    sub.add_parser("rename", help="rename the checked-out tree in place")
    sub.add_parser("merge", help="merge a commit of the original project").add_argument("rev")
    args = ap.parse_args()
    if args.cmd == "merge":
        return merge(args.rev)
    print(f"{rename_checkout(ROOT)} files renamed or changed")
    return 0


if __name__ == "__main__":
    sys.exit(main())

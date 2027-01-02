"""tools/upstream_names.py: the original project's names, and importing its changes under ours."""
import importlib.util
import subprocess
from pathlib import Path

import pytest

_spec = importlib.util.spec_from_file_location("upstream_names", Path(__file__).parent.parent / "tools" / "upstream_names.py")
names = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(names)


@pytest.mark.parametrize("old, new", [
    ("from data2g.arq import engine", "from qrqdelta.arq import engine"),
    ("DATA2G_PROFILE=fm", "QRQDELTA_PROFILE=fm"),
    ("run data2g-host or data2g-monitor", "run qrq-delta-hf-host or qrq-delta-monitor"),
    ("org/cleverdomain/data2g/Share", "io/github/korniza/qrqdelta/Share"),
    ("the config dir's Data2G/data2g.conf", "the config dir's QRQ-Delta HF/qrq-delta-hf.conf"),
    ("import QtQuick\nimport Data2G\n", "import QtQuick\nimport QRQDelta\n"),
    ('engine.loadFromModule("Data2G", "Main")', 'engine.loadFromModule("QRQDelta", "Main")'),
    ('QUrl("qrc:/qt/qml/Data2G/Main.qml")', 'QUrl("qrc:/qt/qml/QRQDelta/Main.qml")'),
    ("Data2G never keys", "QRQ-Delta never keys"),
])
def test_names_are_replaced(old, new):
    assert names.rename_text(old) == new
    assert names.rename_text(new) == new  # a tree renamed already stays as it is


@pytest.mark.parametrize("text", [
    'shake_256(b"data2g single-carrier header")',  # on the air
    'h.command("DATA2G ON")',  # the host port
    'VERSION = f"Data2G {__version__}"',
    "[Data2G](https://github.com/arodland/Data2G)",  # a credit
])
def test_what_others_see_is_kept(text):
    assert names.rename_text(text) == text


def test_licenses_and_binaries_are_kept():
    assert names.rename_bytes("LICENSE_exception", b"Data2G") == b"Data2G"
    assert names.rename_bytes("data2g/codes_data/x.npz", b"\0data2g") == b"\0data2g"


def test_the_on_air_seed_is_the_original_projects():
    """The header code is drawn from it: another name here could not be heard by, or hear, a Data2G station."""
    from qrqdelta import singlecarrier
    assert b'b"data2g single-carrier header"' in Path(singlecarrier.__file__).read_bytes()


@pytest.fixture
def repo(tmp_path, monkeypatch):
    """A renamed fork with a line of its own, and `theirs`: the original, one commit further."""
    monkeypatch.setattr(names, "ROOT", tmp_path)
    for who in ("AUTHOR", "COMMITTER"):
        monkeypatch.setenv(f"GIT_{who}_NAME", "t")
        monkeypatch.setenv(f"GIT_{who}_EMAIL", "t@example.com")

    def git(*args):
        return subprocess.run(["git", *args], cwd=tmp_path, check=True, capture_output=True, text=True).stdout.strip()

    monkeypatch.setattr(names.git, "__kwdefaults__", {"cwd": tmp_path})
    git("init", "-q", "-b", "ours")
    (tmp_path / "data2g").mkdir()
    (tmp_path / "data2g" / "a.py").write_text("import data2g\n\n\n\nX = 1\n\n\n\nY = 1\n")
    git("add", "-A")
    git("commit", "-qm", "base")
    git("switch", "-qc", "theirs")
    (tmp_path / "data2g" / "a.py").write_text("import data2g\n\n\n\nX = 1\n\n\n\nY = 2  # data2g\n")
    (tmp_path / "data2g" / "new.py").write_text("import data2g.a\n")
    git("add", "-A")
    git("commit", "-qm", "their change")
    git("switch", "-q", "ours")
    names.rename_checkout(tmp_path)
    ours = tmp_path / "qrqdelta" / "a.py"
    ours.write_text(ours.read_text().replace("X = 1", "X = 5"))
    git("add", "-A")
    git("commit", "-qm", "renamed, with our change")
    return tmp_path, git


def test_merge_brings_their_change_under_our_names(repo):
    root, git = repo
    assert names.merge("theirs") == 0
    assert (root / "qrqdelta" / "a.py").read_text() == "import qrqdelta\n\n\n\nX = 5\n\n\n\nY = 2  # qrqdelta\n"
    assert (root / "qrqdelta" / "new.py").read_text() == "import qrqdelta.a\n"
    assert not (root / "data2g").exists()
    assert git("rev-parse", "HEAD^2") == git("rev-parse", "theirs")
    assert git("status", "--porcelain") == ""
    head = git("rev-parse", "HEAD")
    assert names.merge("theirs") == 0  # nothing new: no second commit
    assert git("rev-parse", "HEAD") == head


def test_merge_leaves_a_conflict_to_resolve(repo):
    root, git = repo
    ours = root / "qrqdelta" / "a.py"
    ours.write_text(ours.read_text().replace("Y = 1", "Y = 9"))
    git("commit", "-qam", "the same line")
    assert names.merge("theirs") == 1
    assert "<<<<<<<" in ours.read_text()
    git("add", "-A")
    git("commit", "--no-edit", "-q")
    assert git("rev-parse", "HEAD^2") == git("rev-parse", "theirs")

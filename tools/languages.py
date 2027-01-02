"""The program's languages (docs/translation.md): native/languages/<code>.json.

    python tools/languages.py new de Deutsch German   a file to fill in
    python tools/languages.py update                  every file: new texts added (empty), ones gone taken out
    python tools/languages.py check                   CI: fails on a broken translation; counts what is missing

A text left empty shows in English. The texts are found in the sources:
C++'s tr(), text() and QT_TRANSLATE_NOOP, QML's qsTr(), and the web page's T()
and the words in its HTML. Only the standard library.
"""

import json
import re
import sys
from html.parser import HTMLParser
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
NATIVE = ROOT / "native"
LANGUAGES = NATIVE / "languages"
CXX = ["app", "gui", "android-app"]
SKIP = re.compile(r"(^|/)(test_[^/]*|tests?)(/|$)")
# CLDR's plural categories by language; the rest have one and other (app/language.cpp plural()).
PLURALS = {
    "other": "ja zh ko vi th id ms lo my km yue",
    "one few many": "ru uk be pl",
    "one few other": "sr hr bs cs sk lt ro",
    "one two few other": "sl",
    "zero one other": "lv",
    "one two other": "he",
    "zero one two few many other": "ar cy",
    "one two few many other": "ga mt",
}

STRING = r'"(?:[^"\\]|\\.)*"'
STRINGS = rf"(?:{STRING}\s*(?:\+\s*)?)+"  # C++ joins adjacent ones, QML and JS with a +
CALLS = re.compile(rf'(?<![\w.])(?:(?:\w+::)*(?:tr|text|qsTr|T)\(\s*|QT_TRANSLATE_NOOP\(\s*"[^"]*"\s*,\s*)({STRINGS})')


def categories(code: str) -> list[str]:
    for kinds, codes in PLURALS.items():
        if re.split("[-_]", code)[0] in codes.split():
            return kinds.split()
    return ["one", "other"]


def unquote(literals: str) -> str:
    """The text of C++, QML or JS string literals side by side."""
    out = bytearray()
    for lit in re.findall(STRING, literals):
        i, s = 0, lit[1:-1]
        while i < len(s):
            if s[i] != "\\":
                out += s[i].encode()
                i += 1
            elif s[i + 1] == "x":  # "\xE2\x80\xA6": UTF-8 bytes, as MSVC needs them
                out.append(int(s[i + 2 : i + 4], 16))
                i += 4
            elif s[i + 1] == "u":
                out += chr(int(s[i + 2 : i + 6], 16)).encode()
                i += 6
            else:
                out += {"n": "\n", "t": "\t"}.get(s[i + 1], s[i + 1]).encode()
                i += 2
    return out.decode()


def key(text: str) -> str:
    return re.sub(r"&(?=\w)", "", text)  # as app/language.cpp without_mnemonic()


class Words(HTMLParser):
    """The web page's words: what its translate() in index.html walks."""

    ATTRIBUTES = ("title", "placeholder", "aria-label")

    def __init__(self) -> None:
        super().__init__()
        self.found: list[str] = []
        self.inside: list[str] = []

    def handle_starttag(self, tag, attrs):
        if tag in ("script", "style"):
            self.inside.append(tag)
        self.found += [v for k, v in attrs if k in self.ATTRIBUTES and v]

    def handle_endtag(self, tag):
        if self.inside and tag == self.inside[-1]:
            self.inside.pop()

    def handle_data(self, data):
        if not self.inside:
            self.found.append(data)


def is_text(s: str) -> bool:
    return bool(re.search(r"[A-Za-z]{2}", s))


def texts() -> dict[str, list[str]]:
    """Every text to translate and the files it is in, in their order."""
    found: dict[str, list[str]] = {}

    def add(text: str, where: Path) -> None:
        text = key(text)
        if is_text(text):
            at = found.setdefault(text, [])
            if (name := where.relative_to(NATIVE).as_posix()) not in at:
                at.append(name)

    for d in CXX:
        for f in sorted((NATIVE / d).rglob("*")):
            if f.suffix in (".cpp", ".hpp", ".qml") and not SKIP.search(f.relative_to(NATIVE).as_posix()):
                for m in CALLS.finditer(f.read_text(encoding="utf-8")):
                    add(unquote(m[1]), f)
    for f in sorted((NATIVE / "web").glob("*.cpp")) + sorted((NATIVE / "web").glob("*.html")):
        source = f.read_text(encoding="utf-8")
        for m in CALLS.finditer(source):
            add(unquote(m[1]), f)
        if f.suffix == ".html":
            words = Words()
            words.feed(source)
            for w in words.found:
                add(" ".join(w.split()), f)
    return found


def placeholders(s: str) -> list[str]:
    return sorted(re.findall(r"%(?:L?\d+|n)", s))


def problems(code: str, doc: dict, known: dict[str, list[str]]) -> tuple[list[str], int]:
    """What is wrong in a language's file, and how many texts it lacks."""
    bad = [f"{code}: no {k!r}" for k in ("language", "english", "texts") if not doc.get(k) and not (k == "texts" and code == "en")]
    given = doc.get("texts", {})
    for source, t in given.items():
        if source not in known:
            bad.append(f"{code}: not a text of the program any more: {source!r}")
        forms = t if isinstance(t, dict) else {"": t}
        if ("%n" in source) != isinstance(t, dict) and t:
            bad.append(f"{code}: {source!r}: {'needs plural forms' if '%n' in source else 'takes no plural forms'}")
        for form, s in forms.items():
            if form and form not in categories(code):
                bad.append(f"{code}: {source!r}: {form!r} isn't a plural form of this language ({', '.join(categories(code))})")
            # "one" may say "a minute" for "%n minutes"
            if s and placeholders(s) != placeholders(source) and not (form in ("zero", "one", "two") and placeholders(s) == placeholders(source.replace("%n", ""))):
                bad.append(f"{code}: {source!r}: its placeholders are {placeholders(source)}, not {placeholders(s)}")
    wanted = [s for s in known if "%n" in s or code != "en"]
    return bad, sum(1 for s in wanted if not (any(given[s].values()) if isinstance(given.get(s), dict) else given.get(s)))


def write(code: str, doc: dict) -> None:
    (LANGUAGES / f"{code}.json").write_text(json.dumps(doc, ensure_ascii=False, indent=1) + "\n", encoding="utf-8")


def updated(code: str, doc: dict, known: dict[str, list[str]]) -> dict:
    old = doc.get("texts", {})
    empty = {s: dict.fromkeys(categories(code), "") if "%n" in s else "" for s in known if "%n" in s or code != "en"}
    return {"language": doc["language"], "english": doc["english"], "texts": {s: old.get(s) or e for s, e in empty.items()}}


def main(argv: list[str]) -> int:
    known = texts()
    files = {f.stem: json.loads(f.read_text(encoding="utf-8")) for f in sorted(LANGUAGES.glob("*.json"))}
    if argv[:1] == ["new"] and len(argv) == 4:
        code, name, english = argv[1:]
        if code in files:
            print(f"native/languages/{code}.json is there already")
            return 1
        write(code, updated(code, {"language": name, "english": english}, known))
        print(f"native/languages/{code}.json: {len(known)} texts to fill in")
        return 0
    if argv == ["update"]:
        for code, doc in files.items():
            write(code, updated(code, doc, known))
        return 0
    if argv != ["check"]:
        print(__doc__)
        return 2
    wrong: list[str] = []
    for code, doc in files.items():
        bad, missing = problems(code, doc, known)
        wrong += bad
        print(f"{code}: {len(known) - missing if code != 'en' else 'plurals'} translated, {missing} missing")
    print("\n".join(wrong))
    return 1 if wrong else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))

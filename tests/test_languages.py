"""The language files match the program's texts (docs/translation.md)."""

import importlib.util
import json
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location("languages", ROOT / "tools" / "languages.py")
languages = importlib.util.module_from_spec(spec)
spec.loader.exec_module(languages)


def test_the_files_are_sound():
    known = languages.texts()
    assert len(known) > 400  # the sources were found and read
    files = sorted(languages.LANGUAGES.glob("*.json"))
    assert {"en", "el"} <= {f.stem for f in files}
    for f in files:
        bad, _ = languages.problems(f.stem, json.loads(f.read_text(encoding="utf-8")), known)
        assert not bad, "\n".join(bad) + "\nRun: python tools/languages.py update"


def test_a_broken_translation_is_found():
    known = {"Sending to %1": ["x"], "%n minutes": ["x"]}
    doc = {"language": "Deutsch", "english": "German", "texts": {"Sending to %1": "Senden", "%n minutes": {"one": "eine Minute", "other": "Minuten"}, "Gone": "Weg"}}
    bad, missing = languages.problems("de", doc, known)
    assert len(bad) == 3 and missing == 0
    doc["texts"] = {"Sending to %1": "Senden an %1", "%n minutes": {"one": "eine Minute", "other": "%n Minuten"}}
    assert languages.problems("de", doc, known) == ([], 0)


def test_texts_are_found_in_each_kind_of_source():
    known = languages.texts()
    where = {d: any(f.startswith(d) for at in known.values() for f in at) for d in ("app/", "gui/", "web/", "android-app/")}
    assert all(where.values()), where

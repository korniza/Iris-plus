# Translating QRQ-Delta

Guide. The screens are in English, and in any language that has a file in
`native/languages/`. Greek is there. No programming is needed to add one.

## A new language

1. Make the file, with the language's code, its own name and its English name:

       python tools/languages.py new de Deutsch German

2. Fill in `native/languages/de.json`. English is on the left, and your words
   go on the right:

       "Send file…": "Datei senden…",

3. Check it:

       python tools/languages.py check

4. Build, or try it without building: put the file in a folder `languages`
   beside the program's settings file and start the program again. A file there
   also changes the words of a language that is built in.

The language then appears in the first start's list and in Settings, in all
three front ends. A text left empty shows in English, so an unfinished file
is useful already.

## While translating

- Keep `%1`, `%2` where the sentence needs them. They become a name, a number
  or a callsign. Their order may change.
- A name can't be declined, so build the sentence around it. Greek says
  "Αποστολή προς: %1".
- Texts with `%n` have one line for each plural form of the language. `one`
  may leave the number out ("a minute").
- Keep radio and modem terms as operators in your country say them. Greek
  keeps modem, squelch, PTT, TX, burst and interface.
- Help text is for reading by people of any age: short, complete sentences.

## When the program's texts change

`python tools/languages.py update` adds new texts to every file, empty, and
removes the ones that are gone. `check` fails on a file with an unknown text, a
missing `%1` or a wrong plural form, and is run by the tests
(`tests/test_languages.py`). Missing translations don't fail it.

In the code, every text an operator sees goes through `tr()`, `text()`
(`native/app/language.hpp`), `qsTr()` or the web page's `T()`. Log lines stay
in English.

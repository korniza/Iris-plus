// The program's language (docs/translation.md): English, the words in the
// code, or one of the files in native/languages/, one per language, each a
// JSON object of {"English": "translation"}. What a file leaves out shows in
// English. A file in the settings' own folder (languages/ beside the
// config) adds a language, or changes a built-in one, without a build.
//
// A QTranslator, so that tr() and qsTr() take it as they are, whatever class
// or file they are in: the same English is the same translation everywhere.
// Code that is neither uses text(). The web page gets the same words
// (web_ui.cpp puts texts() in it).
#pragma once

#include <QJsonObject>
#include <QLocale>
#include <QString>

#include <vector>

class QSettings;

namespace qrqdelta::app {

struct Language {
    QString code;     // "el"
    QString name;     // in itself: "Ελληνικά"
    QString english;  // "Greek"
};

inline constexpr const char* LANGUAGE_KEY = "language";  // in the settings: a code; none saved: English

const std::vector<Language>& languages();  // English first, then by name
// From now on, for every text asked for after it: what shows already has to ask again. An unknown code: English.
void set_language(const QString& code);
void set_language(const QSettings& s);  // the saved one
QString language();                     // its code
QLocale locale();                       // its numbers and dates
QJsonObject texts();                    // the current one's, English to translation; plurals left out

// A text in the language; one with %n takes its number too.
QString text(const char* english, int n = -1);

// CLDR's plural category of a count (integers only): "one", "two", "few", "many", "zero" or "other".
const char* plural(const QString& code, int n);

}  // namespace qrqdelta::app

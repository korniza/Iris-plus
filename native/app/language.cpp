#include "app/language.hpp"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QJsonDocument>
#include <QSettings>
#include <QTranslator>

#include <algorithm>
#include <initializer_list>
#include <utility>

#include "app/log.hpp"
#include "app/settings.hpp"

namespace qrqdelta::app {

namespace {

constexpr qint64 MAX_FILE = 4 << 20;  // a language file somebody else may have written: no more than this is read

// {"language": "Ελληνικά", "english": "Greek", "texts": {...}}; empty: not one.
QJsonObject read_file(const QString& path) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly) || f.size() > MAX_FILE) return {};
    QJsonParseError bad;
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll(), &bad);
    const QJsonObject o = doc.object();
    if (bad.error) log_line(WARNING, "language file " + path.toStdString() + ": " + bad.errorString().toStdString());
    if (o[QStringLiteral("texts")].isObject() && o[QStringLiteral("language")].isString()) return o;
    return {};
}

QString own_dir() { return QFileInfo(settings_store()->fileName()).absolutePath() + QStringLiteral("/languages"); }

// The built-in file, then the operator's own over it.
QJsonObject read_texts(const QString& code, QJsonObject* about = nullptr) {
    QJsonObject all;
    for (const QString& dir : {QStringLiteral(":/languages"), own_dir()}) {
        const QJsonObject o = read_file(dir + QLatin1Char('/') + code + QStringLiteral(".json"));
        if (o.isEmpty()) continue;
        if (about) *about = o;
        const QJsonObject t = o[QStringLiteral("texts")].toObject();
        for (auto it = t.begin(); it != t.end(); ++it) all[it.key()] = it.value();
    }
    return all;
}

// "&Send file" as the files have it: an underlined letter is English's, and a translator has enough to think of.
QString without_mnemonic(QString s) {
    for (qsizetype i = s.indexOf(QLatin1Char('&')); i >= 0; i = s.indexOf(QLatin1Char('&'), i + 1))
        if (i + 1 < s.size() && s[i + 1].isLetterOrNumber()) s.remove(i, 1);
    return s;
}

class Translator : public QTranslator {
public:
    void set(const QString& code) {
        code_ = code;
        words_.clear();
        plurals_.clear();
        // English's own file has its plurals: under every other language too, where it has none
        for (const QString& c : code == QLatin1String("en") ? QStringList{code} : QStringList{QStringLiteral("en"), code}) {
            const QJsonObject t = read_texts(c);
            for (auto it = t.begin(); it != t.end(); ++it) {
                if (it.value().isString() && !it.value().toString().isEmpty()) words_[it.key()] = it.value().toString();
                if (it.value().isObject() && !it.value().toObject().isEmpty()) plurals_[it.key()] = {c, it.value().toObject()};
            }
        }
    }
    QString translate(const char* /*context*/, const char* source, const char* /*about*/ = nullptr, int n = -1) const override {
        const QString key = without_mnemonic(QString::fromUtf8(source));
        if (n >= 0)
            if (const auto it = plurals_.find(key); it != plurals_.end()) {
                const auto& [code, forms] = *it;
                QString s = forms[QLatin1String(plural(code, n))].toString();
                if (s.isEmpty()) s = forms[QStringLiteral("other")].toString();
                if (!s.isEmpty()) return s;
            }
        return words_.value(key);  // null: Qt shows the source
    }
    bool isEmpty() const override { return false; }
    const QString& code() const { return code_; }
    QJsonObject words() const {
        QJsonObject o;
        for (auto it = words_.begin(); it != words_.end(); ++it) o[it.key()] = it.value();
        return o;
    }

private:
    QString code_ = QStringLiteral("en");
    QHash<QString, QString> words_;
    QHash<QString, std::pair<QString, QJsonObject>> plurals_;
};

Translator& translator() {
    static Translator* const t = new Translator;  // left to the process, as the application is by then
    return *t;
}

}  // namespace

const std::vector<Language>& languages() {
    static const std::vector<Language> ALL = [] {
        std::vector<Language> out{{QStringLiteral("en"), QStringLiteral("English"), QStringLiteral("English")}};
        QStringList codes;
        for (const QString& dir : {QStringLiteral(":/languages"), own_dir()})
            for (const QFileInfo& f : QDir(dir).entryInfoList({QStringLiteral("*.json")}, QDir::Files))
                if (const QString c = f.completeBaseName(); c != QLatin1String("en") && !codes.contains(c)) codes << c;
        for (const QString& c : codes) {
            QJsonObject about;
            read_texts(c, &about);
            if (!about.isEmpty()) out.push_back({c, about[QStringLiteral("language")].toString(), about[QStringLiteral("english")].toString()});
        }
        std::sort(out.begin() + 1, out.end(), [](const Language& a, const Language& b) { return a.english < b.english; });
        return out;
    }();
    return ALL;
}

void set_language(const QString& code) {
    const auto& all = languages();
    const bool known = std::any_of(all.begin(), all.end(), [&](const Language& l) { return l.code == code; });
    translator().set(known ? code : QStringLiteral("en"));
    QCoreApplication::removeTranslator(&translator());  // and back: Qt tells the widgets and QML
    QCoreApplication::installTranslator(&translator());
}

void set_language(const QSettings& s) { set_language(s.value(QLatin1String(LANGUAGE_KEY)).toString()); }

QString language() { return translator().code(); }

QLocale locale() {
    // English here is any amateur's: 24 hour clock, the day before the month
    return language() == QLatin1String("en") ? QLocale(QLocale::English, QLocale::UnitedKingdom) : QLocale(language());
}

QJsonObject texts() { return translator().words(); }

QString text(const char* english, int n) { return QCoreApplication::translate("", english, nullptr, n); }

// CLDR 45's cardinal rules (unicode.org/cldr/charts/45/supplemental/language_plural_rules.html), the integers' half of them.
const char* plural(const QString& code, int n) {
    const QString l = code.section(QLatin1Char('_'), 0, 0).section(QLatin1Char('-'), 0, 0);
    const auto is = [&](std::initializer_list<const char*> of) { return std::any_of(of.begin(), of.end(), [&](const char* c) { return l == QLatin1String(c); }); };
    const int d = n % 10, h = n % 100;
    const auto in = [](int x, int from, int to) { return x >= from && x <= to; };
    if (is({"ja", "zh", "ko", "vi", "th", "id", "ms", "lo", "my", "km", "yue"})) return "other";
    if (is({"fr", "hy", "hi", "fa", "bn", "gu", "kn", "am", "zu"}) || code == QLatin1String("pt_BR") || code == QLatin1String("pt-BR")) return n <= 1 ? "one" : "other";
    if (is({"ru", "uk", "be", "sr", "hr", "bs"})) {
        if (d == 1 && h != 11) return "one";
        if (in(d, 2, 4) && !in(h, 12, 14)) return "few";
        return is({"sr", "hr", "bs"}) ? "other" : "many";
    }
    if (is({"pl"})) return n == 1 ? "one" : in(d, 2, 4) && !in(h, 12, 14) ? "few" : "many";
    if (is({"cs", "sk"})) return n == 1 ? "one" : in(n, 2, 4) ? "few" : "other";
    if (is({"sl"})) return h == 1 ? "one" : h == 2 ? "two" : in(h, 3, 4) ? "few" : "other";
    if (is({"lt"})) return d == 1 && !in(h, 11, 19) ? "one" : d >= 2 && !in(h, 11, 19) ? "few" : "other";
    if (is({"lv"})) return d == 0 || in(h, 11, 19) ? "zero" : d == 1 ? "one" : "other";
    if (is({"ro"})) return n == 1 ? "one" : n == 0 || in(h, 1, 19) ? "few" : "other";
    if (is({"he"})) return n == 1 ? "one" : n == 2 ? "two" : "other";
    if (is({"ar"})) return n == 0 ? "zero" : n == 1 ? "one" : n == 2 ? "two" : in(h, 3, 10) ? "few" : in(h, 11, 99) ? "many" : "other";
    if (is({"ga"})) return n == 1 ? "one" : n == 2 ? "two" : in(n, 3, 6) ? "few" : in(n, 7, 10) ? "many" : "other";
    if (is({"cy"})) return n == 0 ? "zero" : n == 1 ? "one" : n == 2 ? "two" : n == 3 ? "few" : n == 6 ? "many" : "other";
    if (is({"mt"})) return n == 1 ? "one" : n == 2 ? "two" : n == 0 || in(h, 3, 10) ? "few" : in(h, 11, 19) ? "many" : "other";
    if (is({"is", "mk"})) return d == 1 && h != 11 ? "one" : "other";
    return n == 1 ? "one" : "other";
}

}  // namespace qrqdelta::app

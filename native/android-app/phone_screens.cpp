#include "phone_screens.hpp"

#include <QCoreApplication>
#include <QDateTime>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QQmlEngine>
#include <QSettings>

#include <algorithm>
#include <cmath>
#include <exception>
#include <stdexcept>

#include "app/files_view.hpp"
#include "app/language.hpp"
#include "app/photo.hpp"
#include "generated/config.hpp"

namespace app = qrqdelta::app;
using qrqdelta::androidapp::phone;

namespace qrqdelta::androidapp {

Phone& phone() {
    static Phone* const p = new Phone;  // left to the process, as the modem is (modem.cpp)
    return *p;
}

}  // namespace qrqdelta::androidapp

namespace {

constexpr int REFRESH_MS = 1000, TEST_POLL_MS = 200;
constexpr double TEST_KEY_S = 2.0;
constexpr auto LISTEN = std::chrono::seconds(3);  // the sound test hears the loudest of this long
constexpr qint64 MAX_PHOTO = 100 << 20;           // as gui/files_page.cpp: read to be shrunk; anything else, no more than can be sent

QString setting(const char* key) { return QSettings().value(QLatin1String(key)).toString(); }

}  // namespace

// -- files

PhoneFiles::PhoneFiles(QObject* parent) : QObject(parent) {
    timer_.setInterval(REFRESH_MS);
    connect(&timer_, &QTimer::timeout, this, &PhoneFiles::refresh);
    connect(qGuiApp, &QGuiApplication::applicationStateChanged, this, [this](Qt::ApplicationState s) {
        if (s == Qt::ApplicationActive) photo_taken();
    });
    watch();
    timer_.start();
}

PhoneFiles::~PhoneFiles() {
    if (auto* f = phone().files()) f->changed = nullptr;
}

void PhoneFiles::watch() {
    if (auto* f = phone().files()) f->changed = [this] { refresh(); };
    refresh();
}

bool PhoneFiles::available() const { return qrqdelta::config::PROFILE == "fm"; }
bool PhoneFiles::on() const { return phone().files() != nullptr; }
void PhoneFiles::setOn(bool on) {
    if (on == this->on()) return;
    cancel();
    phone().set_files(on);
    watch();
    Q_EMIT onChanged();
}

void PhoneFiles::refresh() {
    auto* f = phone().files();
    QVariantMap now = f ? app::files_view(*f, phone().stopped_why()).toVariantMap() : QVariantMap{};
    if (now == view_) return;  // a list made again loses the screen reader's place in it
    view_ = std::move(now);
    Q_EMIT changed();
}

void PhoneFiles::offer(const QUrl& file, const QString& call) {
    // content:// as Android gave it, which QFile opens; encoded, as the permission to read it is for exactly that
    const QString path = file.isLocalFile() ? file.toLocalFile() : file.toString(QUrl::FullyEncoded);
    offer_file(path, QFileInfo(path).fileName(), call);
}

void PhoneFiles::offer_file(const QString& path, const QString& name, const QString& call) {
    const qint64 most = app::is_photo(name) ? MAX_PHOTO : app::FileTransfer::MAX_SIZE;
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return Q_EMIT error(tr("Can't read %1.").arg(name));
    // read, not asked how big it is: not every app that has files to give knows
    const QByteArray content = f.read(most + 1);
    if (content.size() > most)
        return Q_EMIT error(tr("The file is too big. The biggest file that can be sent is %1.").arg(app::size_text(app::FileTransfer::MAX_SIZE)));
    content_ = content;
    name_ = name;
    small_ = app::small_photo(name_, content_);
    offered_ = {{QStringLiteral("name"), name_}};
    if (call.isEmpty() || !to(call).isEmpty()) Q_EMIT offeredChanged();
}

void PhoneFiles::takePhoto(const QString& call) {
    photo_for_ = call;
    photo_ = phone().take_photo();
    if (photo_.isEmpty()) Q_EMIT error(tr("The camera couldn't be opened."));
}

// The app is in front again: with the picture, or without one if the operator went back.
void PhoneFiles::photo_taken() {
    if (photo_.isEmpty()) return;
    const QString path = std::exchange(photo_, {});
    if (QFileInfo(path).size() > 0)
        offer_file(path, QStringLiteral("photo-%1.jpg").arg(QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmm"))), photo_for_);
    QFile::remove(path);
}

QString PhoneFiles::to(const QString& typed) {
    auto* f = phone().files();
    const QString call = typed.trimmed().toUpper();
    if (!f || offered_.isEmpty()) return {};
    if (!app::Files::is_call(call)) return call.isEmpty() ? tr("Choose a station above, or type its callsign.") : tr("%1 isn't a callsign.").arg(call);
    offered_ = app::confirm_view(*f, call, name_, content_.size(), small_.size()).toVariantMap();
    Q_EMIT offeredChanged();
    return {};
}

void PhoneFiles::send(bool small) {
    auto* f = phone().files();
    const QString call = offered_.value(QStringLiteral("call")).toString();
    if (!f || call.isEmpty()) return;
    small = small && !small_.isEmpty();
    if (!f->send(call, small ? app::small_photo_name(name_) : name_, small ? small_ : content_))
        return Q_EMIT error(tr("The radio is busy, or another program is using it. Try again in a minute."));
    cancel();
    refresh();
}

void PhoneFiles::cancel() {
    content_.clear();
    small_.clear();
    if (offered_.isEmpty()) return;
    offered_.clear();
    Q_EMIT offeredChanged();
}

void PhoneFiles::stop() {
    if (auto* f = phone().files()) f->stop();
}
void PhoneFiles::again() {
    if (auto* f = phone().files()) f->again();
}
void PhoneFiles::dismiss() {
    if (auto* f = phone().files()) f->dismiss();
    refresh();
}
void PhoneFiles::answer(bool accept, bool add) {
    if (auto* f = phone().files()) f->answer(accept, add);
}

QString PhoneFiles::setContact(const QString& typed, const QString& name) {
    const QString call = typed.trimmed().toUpper();
    auto* f = phone().files();
    if (f && !f->set_contact(call, name.simplified())) return call.isEmpty() ? tr("Type a callsign.") : tr("%1 isn't a callsign.").arg(call);
    refresh();
    return {};
}
void PhoneFiles::removeContact(const QString& call) {
    if (auto* f = phone().files()) f->remove_contact(call);
    refresh();
}

void PhoneFiles::open(const QString& path) { hand_over(path, true); }
void PhoneFiles::share(const QString& path) { hand_over(path, false); }
void PhoneFiles::hand_over(const QString& path, bool open) {
    auto* f = phone().files();
    if (!f) return;
    // one of the received ones only, and a program never to be opened
    const auto& all = f->received();
    const auto it = std::find_if(all.begin(), all.end(), [&](const app::ReceivedFile& r) { return r.path == path; });
    if (it == all.end() || (open && app::runs_when_opened(it->name))) return;
    const QString name = it->name;
    if (!phone().hand_over(path, open))
        return Q_EMIT error(open ? tr("No app on this phone opens %1.").arg(name) : tr("Android couldn't open its share sheet."));
    f->mark_seen(path);
    refresh();
}

// -- setup

PhoneSetup::PhoneSetup(QObject* parent) : QObject(parent) {
    timer_.setInterval(TEST_POLL_MS);
    connect(&timer_, &QTimer::timeout, this, &PhoneSetup::poll);
}

bool PhoneSetup::first() const { return app::first_start(phone().load_args(), QSettings()); }
bool PhoneSetup::startsModem() const {
    return phone().files() && phone().load_args().mycall && QSettings().value(QLatin1String(app::SETUP_KEY), false).toBool();
}

QVariantList PhoneSetup::languages() const {
    QVariantList out;
    for (const app::Language& l : app::languages())
        out << QVariantMap{{QStringLiteral("code"), l.code}, {QStringLiteral("name"), l.name}, {QStringLiteral("english"), l.name == l.english ? QString() : l.english}};
    return out;
}
QString PhoneSetup::language() const { return app::language(); }
void PhoneSetup::setLanguage(const QString& code) {
    if (code == app::language()) return;
    app::set_language(code);
    QSettings().setValue(QLatin1String(app::LANGUAGE_KEY), app::language());
    if (auto* e = qmlEngine(this)) e->retranslate();
    Q_EMIT languageChanged();
    Q_EMIT changed();
}

QString PhoneSetup::call() const { return QString::fromStdString(phone().load_args().mycall.value_or("")); }
QString PhoneSetup::name() const { return setting(app::NAME_KEY); }
QString PhoneSetup::radio() const {
    const QString saved = setting(app::RADIO_KEY);
    return saved.isEmpty() ? QString::fromLatin1(app::radio_kinds().front().id) : saved;
}
bool PhoneSetup::flat() const { return phone().load_args().tx_path == "flat"; }
QVariantList PhoneSetup::radios() const { return app::radios_view().toVariantList(); }
QVariantMap PhoneSetup::cable() const { return app::cable_view(cable_).toVariantMap(); }

QString PhoneSetup::setCall(const QString& typed, const QString& name) {
    const QString call = typed.trimmed().toUpper();
    if (!app::Files::is_call(call)) return call.isEmpty() ? tr("Type your callsign.") : tr("%1 isn't a callsign.").arg(call);
    app::Args a = phone().load_args();
    a.mycall = call.toStdString();
    phone().save_args(a);
    QSettings().setValue(QLatin1String(app::NAME_KEY), name.simplified());
    Q_EMIT changed();
    return {};
}

void PhoneSetup::lookForCable() {
    cable_ = phone().find_cable();
    Q_EMIT changed();
}

void PhoneSetup::setRadio(const QString& radio, bool flat) {
    QSettings().setValue(QLatin1String(app::RADIO_KEY), radio);
    phone().save_args(app::set_radio(phone().load_args(), radio.toStdString(), flat, cable_));
    Q_EMIT changed();
}

void PhoneSetup::setTesting(bool on) {
    if (on == testing()) return;
    peaks_.clear();
    keyed_ = {};
    test_ = {{QStringLiteral("tx"), QString()}};
    if (on) timer_.start();
    else timer_.stop();
    Q_EMIT testChanged();
}

void PhoneSetup::transmit() {
    try {
        auto* s = phone().station();
        if (!s) throw std::runtime_error(tr("the modem isn't running").toStdString());
        if (!s->rig_open()) throw std::runtime_error(tr("the PTT port can't be opened").toStdString());
        keyed_ = s->test_ptt(TEST_KEY_S);
        test_[QStringLiteral("tx")] = QStringLiteral("keyed");
    } catch (const std::exception& e) {
        test_[QStringLiteral("tx")] = QStringLiteral("failed");
        test_[QStringLiteral("why")] = QString::fromUtf8(e.what());
    }
    Q_EMIT testChanged();
}

void PhoneSetup::poll() {
    auto* s = phone().station();
    const auto now = std::chrono::steady_clock::now();
    if (s && !s->ptt()) {
        std::uint64_t total = 0;
        bool tx = false;
        double peak = 0;
        for (const double x : s->input_tail(qrqdelta::config::FS / 10, &total, &tx)) peak = std::max(peak, std::abs(x));
        if (!tx) peaks_.push_back({now, peak});
    }
    while (!peaks_.empty() && now - peaks_.front().first > LISTEN) peaks_.pop_front();
    QVariantMap t = test_;
    t[QStringLiteral("running")] = s != nullptr;
    if (!peaks_.empty()) {
        double loudest = 0;
        for (const auto& p : peaks_) loudest = std::max(loudest, p.second);
        t[QStringLiteral("sound")] = app::sound_view(loudest).toVariantMap();
    }
    if (keyed_.valid() && keyed_.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
        try {
            keyed_.get();
            t[QStringLiteral("tx")] = QStringLiteral("done");
        } catch (const std::exception& e) {
            t[QStringLiteral("tx")] = QStringLiteral("failed");
            t[QStringLiteral("why")] = QString::fromUtf8(e.what());
        }
    }
    if (t == test_) return;
    test_ = std::move(t);
    Q_EMIT testChanged();
}

void PhoneSetup::finish() {
    setTesting(false);
    QSettings().setValue(QLatin1String(app::SETUP_KEY), true);
}

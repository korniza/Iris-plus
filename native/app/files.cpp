#include "app/files.hpp"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSettings>
#include <QStandardPaths>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <iterator>
#include <utility>

#include "app/log.hpp"
#include "app/settings.hpp"
#include "app/station.hpp"
#include "arq/frames.hpp"
#include "config/brand.hpp"

namespace data2g::app {

namespace {

constexpr int TICK_MS = 250;
// Before a contact has a file of its own to go by: what docs/speedtests found a handheld's NARROW session to carry,
// less the turnarounds of a short file; HF's is a middling channel's.
constexpr double DEFAULT_BYTES_PER_S = config::PROFILE == "fm" ? 7000.0 / 8 : 800.0 / 8;
constexpr double SETUP_S = 10.0;  // the call, the offer and its answer
constexpr std::size_t MAX_RECEIVED = 200;  // listed; the files themselves stay
constexpr std::size_t MAX_HEARD = 50;
constexpr int PART_DAYS = 7;  // a part of a file nobody went on with

double steady_s() {
    return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}
std::int64_t now_ms() { return QDateTime::currentMSecsSinceEpoch(); }

QString without_ssid(const QString& call) { return call.section(QLatin1Char('-'), 0, 0); }

QJsonArray read_list(const QString& path) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return {};
    return QJsonDocument::fromJson(f.readAll()).array();
}

void write_list(const QString& path, const QJsonArray& a) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly) || f.write(QJsonDocument(a).toJson()) < 0 || !f.commit())
        log_line(ERROR, "can't write " + path.toStdString() + ": " + f.errorString().toStdString());
}

}  // namespace

bool is_photo(const QString& name) {
    static const QStringList PHOTO = {"jpg", "jpeg", "png", "bmp", "webp", "heic", "tif", "tiff"};
    return PHOTO.contains(QFileInfo(name).suffix(), Qt::CaseInsensitive);
}

QString default_files_dir() {
#ifdef Q_OS_ANDROID
    return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/files");
#else
    const QFileInfo conf(settings_store()->fileName());  // two radios' settings (--config), two lists
    return conf.absolutePath() + QLatin1Char('/') + conf.completeBaseName() + QStringLiteral("-files");
#endif
}

QString default_received_dir() {
#ifdef Q_OS_ANDROID
    return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/received");
#else
    return QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation) + QLatin1Char('/') +
           QString::fromStdString(std::string(config::NAME));
#endif
}

Files::Files(QString dir, QString received, QObject* parent) : QObject(parent), dir_(std::move(dir)), received_dir_(std::move(received)) {
    load();
    transfer_ = std::make_unique<FileTransfer>(
        FileTransfer::Link{[this](const std::string& line) { if (station_) station_->own_command(line); },
                           [this](const QByteArray& d) { if (station_) station_->own_data(d); }},
        FileTransfer::Hooks{[this](const FileOffer& o) {
                                return find(o.call) ? FileTransfer::Decision::ACCEPT : FileTransfer::Decision::ASK;
                            },
                            [this](const FileOffer& o, const QString& part) { return keep(o, part); }, [this] { transfer_changed(); }},
        dir_ + QStringLiteral("/parts"));
    timer_.setInterval(TICK_MS);
    connect(&timer_, &QTimer::timeout, this, [this] {
        transfer_->tick(steady_s(), station_ ? station_->link().tx_bytes : 0);
        if (const double r = transfer_->bytes_per_s(); r > 0) rate_ = r;
    });
    timer_.start();
}

Files::~Files() { detach(); }

void Files::attach(Station& s) {
    station_ = &s;
    s.set_own_client({[this](const std::string& line) { transfer_->on_line(line); }, [this](const QByteArray& d) { transfer_->on_data(d); },
                      [this](const std::string& call) { heard(QString::fromStdString(call)); },
                      [this](bool has) {
                          has_modem_ = has;
                          if (!has) transfer_->reset();
                          note_change();
                      }});
}

void Files::detach() {
    if (station_) station_->set_own_client({});
    station_ = nullptr;
    has_modem_ = false;
    transfer_->reset();
    note_change();
}

void Files::note_change() {
    if (std::exchange(change_told_, true)) return;
    QMetaObject::invokeMethod(this, [this] {
        change_told_ = false;
        if (changed) changed();
    }, Qt::QueuedConnection);
}

Files::Ready Files::ready() const {
    if (!station_ || !station_->running()) return Ready::STOPPED;
    if (!is_call(QString::fromStdString(station_->args().mycall.value_or("")))) return Ready::NO_CALLSIGN;
    if (transfer_->active()) return Ready::UNDER_WAY;
    return has_modem_ ? Ready::YES : Ready::OTHER_PROGRAM;
}

bool Files::is_call(const QString& call) {
    static const QRegularExpression CALL(QStringLiteral("^(?=.*[0-9])(?=.*[A-Z])[A-Z0-9/]{3,10}(-[0-9]{1,2})?$"));
    if (!CALL.match(call).hasMatch() || call == QLatin1String("NOCALL")) return false;
    try {
        arq::pack_call(call.toStdString());
        return true;
    } catch (const std::exception&) {
        return false;
    }
}

// The one saved with this SSID, else the same callsign's with another or none.
const Contact* Files::find(const QString& call) const {
    for (const auto& c : contacts_)
        if (c.call == call) return &c;
    for (const auto& c : contacts_)
        if (without_ssid(c.call) == without_ssid(call)) return &c;
    return nullptr;
}
Contact* Files::find(const QString& call) { return const_cast<Contact*>(std::as_const(*this).find(call)); }

Contact Files::contact(const QString& call) const {
    if (const Contact* c = find(call)) return *c;
    for (const auto& c : heard_)
        if (c.call == call) return c;
    return {call, {}, 0, 0, false};
}

std::vector<Contact> Files::stations() const {
    std::vector<Contact> out = contacts_;
    const auto latest = [](const Contact& a, const Contact& b) { return a.heard_ms > b.heard_ms; };
    std::stable_sort(out.begin(), out.end(), latest);
    std::vector<Contact> others;
    for (const auto& h : heard_)
        if (now_ms() - h.heard_ms < HEARD_MS && !find(h.call)) others.push_back(h);
    std::stable_sort(others.begin(), others.end(), latest);
    out.insert(out.end(), others.begin(), others.end());
    return out;
}

bool Files::set_contact(const QString& call_as_typed, const QString& name) {
    const QString call = call_as_typed.trimmed().toUpper();
    if (!is_call(call)) return false;
    const QString called = name.simplified().left(40);
    auto it = std::find_if(contacts_.begin(), contacts_.end(), [&](const Contact& c) { return c.call == call; });
    if (it == contacts_.end()) {
        Contact c = contact(call);  // what was heard of it
        c.call = call;
        c.saved = true;
        contacts_.push_back(c);
        it = std::prev(contacts_.end());
    }
    it->name = called;
    std::erase_if(heard_, [&](const Contact& c) { return c.call == call; });
    save_contacts();
    note_change();
    return true;
}

void Files::remove_contact(const QString& call) {
    if (!std::erase_if(contacts_, [&](const Contact& c) { return c.call == call; })) return;
    save_contacts();
    note_change();
}

void Files::heard(const QString& from) {
    const QString call = from.toUpper();
    if (!is_call(call)) return;  // the monitor's "W1AW's session", or a hash
    if (station_ && without_ssid(call) == without_ssid(QString::fromStdString(station_->args().mycall.value_or("")).toUpper())) return;
    const auto t = now_ms();
    if (Contact* c = find(call)) {
        const bool save = t - c->heard_ms > 60 * 1000;  // not a write per burst
        c->heard_ms = t;
        if (save) save_contacts();
    } else {
        auto it = std::find_if(heard_.begin(), heard_.end(), [&](const Contact& h) { return h.call == call; });
        if (it == heard_.end()) {
            if (heard_.size() >= MAX_HEARD)
                heard_.erase(std::min_element(heard_.begin(), heard_.end(), [](const Contact& a, const Contact& b) { return a.heard_ms < b.heard_ms; }));
            it = heard_.insert(heard_.end(), {call, {}, 0, 0, false});
        }
        it->heard_ms = t;
    }
    note_change();
}

bool Files::send(const QString& to, const QString& name, const QByteArray& content) {
    const QString call = to.trimmed().toUpper();
    if (ready() != Ready::YES || !is_call(call)) return false;
    rate_ = 0;
    return transfer_->send(QString::fromStdString(*station_->args().mycall), settings_store()->value(QStringLiteral("files/my_name")).toString(), call, name, content);
}

bool Files::again() {
    if (transfer_->state() != FileTransfer::State::FAILED || !transfer_->sending()) return false;
    const auto o = transfer_->offer();
    const QByteArray content = transfer_->content();
    return send(o.call, o.name, content);
}

void Files::answer(bool accept, bool add_contact) {
    if (transfer_->state() != FileTransfer::State::ASKING) return;
    const auto o = transfer_->offer();
    if (accept && add_contact) set_contact(o.call, o.sender);
    transfer_->answer(accept);
}

void Files::dismiss() {
    if (transfer_->state() == FileTransfer::State::RECEIVED) mark_seen(transfer_->saved());
    transfer_->dismiss();
}

double Files::estimate_s(const QString& call, std::int64_t bytes) const {
    const double r = contact(call).bytes_per_s;
    return SETUP_S + static_cast<double>(bytes) / (r > 0 ? r : DEFAULT_BYTES_PER_S);
}

std::optional<double> Files::left_s() const {
    const auto s = transfer_->state();
    if (s != FileTransfer::State::SENDING && s != FileTransfer::State::RECEIVING) return std::nullopt;
    const double c = contact(transfer_->offer().call).bytes_per_s, r = rate_ > 0 ? rate_ : c > 0 ? c : DEFAULT_BYTES_PER_S;
    return static_cast<double>(transfer_->offer().size - transfer_->done()) / r;
}

void Files::transfer_changed() {
    using State = FileTransfer::State;
    const State s = transfer_->state();
    if (s != last_) {
        if (s == State::SENDING || s == State::RECEIVING) rate_ = 0;
        if (s == State::SENT || s == State::RECEIVED || s == State::FAILED) ended_ms_ = now_ms();
        if ((s == State::SENT || s == State::RECEIVED) && rate_ > 0)
            if (Contact* c = find(transfer_->offer().call)) {
                c->bytes_per_s = rate_;
                save_contacts();
            }
        last_ = s;
    }
    note_change();
}

QString Files::keep(const FileOffer& o, const QString& part) {
    if (!QDir().mkpath(received_dir_)) return {};
    const QFileInfo f(o.name);
    QString path = received_dir_ + QLatin1Char('/') + o.name;
    for (int i = 2; QFileInfo::exists(path); ++i)  // never over another file
        path = QStringLiteral("%1/%2 (%3)%4").arg(received_dir_, f.completeBaseName()).arg(i).arg(f.suffix().isEmpty() ? QString() : QLatin1Char('.') + f.suffix());
    if (!QFile::rename(part, path)) {  // never overwrites either
        log_line(ERROR, "can't save the received file as " + path.toStdString());
        return {};
    }
    received_.insert(received_.begin(), {path, QFileInfo(path).fileName(), o.call, o.size, now_ms(), false});
    if (received_.size() > MAX_RECEIVED) received_.resize(MAX_RECEIVED);
    save_received();
    return path;
}

void Files::mark_seen(const QString& path) {
    for (auto& r : received_)
        if (r.path == path && !std::exchange(r.seen, true)) {
            save_received();
            note_change();
        }
}

int Files::unseen() const {
    return static_cast<int>(std::count_if(received_.begin(), received_.end(), [](const ReceivedFile& r) { return !r.seen; }));
}

void Files::load() {
    for (const auto& v : read_list(dir_ + QStringLiteral("/contacts.json"))) {
        const QJsonObject o = v.toObject();
        const QString call = o[QStringLiteral("call")].toString().toUpper();
        if (is_call(call))
            contacts_.push_back({call, o[QStringLiteral("name")].toString(), static_cast<std::int64_t>(o[QStringLiteral("heard")].toDouble()),
                                 std::max(o[QStringLiteral("bytes_per_s")].toDouble(), 0.0), true});
    }
    for (const auto& v : read_list(dir_ + QStringLiteral("/received.json"))) {
        const QJsonObject o = v.toObject();
        ReceivedFile r{o[QStringLiteral("path")].toString(), {}, o[QStringLiteral("call")].toString(), static_cast<std::int64_t>(o[QStringLiteral("size")].toDouble()),
                       static_cast<std::int64_t>(o[QStringLiteral("when")].toDouble()), o[QStringLiteral("seen")].toBool()};
        r.name = QFileInfo(r.path).fileName();
        if (QFileInfo::exists(r.path)) received_.push_back(r);  // not one the operator has moved or deleted
    }
    for (const auto& f : QDir(dir_ + QStringLiteral("/parts")).entryInfoList({QStringLiteral("*.part")}, QDir::Files))
        if (f.lastModified().daysTo(QDateTime::currentDateTime()) > PART_DAYS) QFile::remove(f.absoluteFilePath());
}

void Files::save_contacts() {
    QJsonArray a;
    for (const auto& c : contacts_)
        a.append(QJsonObject{{"call", c.call}, {"name", c.name}, {"heard", static_cast<double>(c.heard_ms)}, {"bytes_per_s", c.bytes_per_s}});
    write_list(dir_ + QStringLiteral("/contacts.json"), a);
}

void Files::save_received() {
    QJsonArray a;
    for (const auto& r : received_)
        a.append(QJsonObject{{"path", r.path}, {"call", r.call}, {"size", static_cast<double>(r.size)}, {"when", static_cast<double>(r.when_ms)}, {"seen", r.seen}});
    write_list(dir_ + QStringLiteral("/received.json"), a);
}

const char* Files::state_name(FileTransfer::State s) {
    static constexpr const char* NAMES[] = {"idle", "calling", "offering", "waiting", "sending", "sent", "asking", "receiving", "received", "failed"};
    return NAMES[static_cast<int>(s)];
}
const char* Files::failure_name(FileTransfer::Failure f) {
    static constexpr const char* NAMES[] = {"", "no_answer", "cant_call", "not_ours", "declined", "nobody_there", "too_big", "cant_save", "lost", "damaged", "stopped"};
    return NAMES[static_cast<int>(f)];
}
const char* Files::ready_name(Ready r) {
    static constexpr const char* NAMES[] = {"yes", "stopped", "no_callsign", "other_program", "under_way"};
    return NAMES[static_cast<int>(r)];
}

QJsonObject Files::json() const {
    QJsonArray st, rx;
    for (const auto& c : stations())
        st.append(QJsonObject{{"call", c.call}, {"name", c.name}, {"heard", static_cast<double>(c.heard_ms)}, {"saved", c.saved},
                              {"bytes_per_s", c.bytes_per_s > 0 ? c.bytes_per_s : DEFAULT_BYTES_PER_S}});
    for (std::size_t i = 0; i < received_.size(); ++i) {
        const auto& r = received_[i];
        const Contact c = contact(r.call);
        rx.append(QJsonObject{{"id", static_cast<double>(r.when_ms)}, {"path", r.path}, {"name", r.name}, {"call", r.call}, {"from", c.title()},
                              {"size", static_cast<double>(r.size)}, {"when", static_cast<double>(r.when_ms)}, {"seen", r.seen}, {"runs", runs_when_opened(r.name)}});
    }
    const auto& t = *transfer_;
    const Contact peer = contact(t.offer().call);
    const auto left = left_s();
    return {{"ready", ready_name(ready())},
            {"setup_s", SETUP_S},
            {"stations", st},
            {"received", rx},
            {"unseen", unseen()},
            {"transfer", QJsonObject{{"state", state_name(t.state())}, {"failure", failure_name(t.failure())}, {"sending", t.sending()}, {"stopping", t.stopping()},
                                     {"call", t.offer().call}, {"title", peer.title()}, {"contact", peer.saved}, {"sender", t.offer().sender}, {"file", t.offer().name},
                                     {"size", static_cast<double>(t.offer().size)}, {"done", static_cast<double>(t.done())},
                                     {"left_s", left ? QJsonValue(std::ceil(*left)) : QJsonValue()}, {"ended", static_cast<double>(ended_ms_)}, {"path", t.saved()},
                                     {"estimate_s", estimate_s(t.offer().call, t.offer().size)}, {"runs", runs_when_opened(t.offer().name)}}}};
}

}  // namespace data2g::app

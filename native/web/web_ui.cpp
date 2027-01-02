#include "web_ui.hpp"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRandomGenerator>
#include <QSettings>
#include <QTcpSocket>
#include <QTimer>
#include <QUrl>
#include <QUrlQuery>
#include <QWebSocket>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <stdexcept>
#include <utility>

#include "config/brand.hpp"
#include "app/files_view.hpp"
#include "app/language.hpp"
#include "app/log_dir.hpp"
#include "app/radio_setup.hpp"
#include "app/settings.hpp"
#include "app/spectrum.hpp"
#include "app/web_password.hpp"
#include "arq/modes.hpp"
#include "arq/session.hpp"
#include "arq/sounding.hpp"
#include "generated/config.hpp"
#include "rig/cm108.hpp"
#ifdef QRQDELTA_HAVE_RIG
#include "rig/hamlib/hamlib.hpp"
#endif

namespace qrqdelta::web {

namespace {

constexpr qsizetype MAX_REQUEST = 1 << 20;
constexpr qsizetype MAX_HEADERS = 64 << 10;
constexpr const char* SEND_FILE = "/api/files/send";  // the one request that may be as big as a file
constexpr double TEST_KEY_S = 2.0;                    // gui/setup_wizard.cpp's: long enough to look at the radio
constexpr auto TEST_LISTEN = std::chrono::seconds(3);
// The waterfall's dB ranges (gui/waterfall.cpp's): TX audio is full scale, so its own.
constexpr double DB_FLOOR = -95.0, DB_CEIL = -20.0, TX_DB_FLOOR = -80.0, TX_DB_CEIL = -15.0;

QString qs(const std::string& s) { return QString::fromStdString(s); }

QByteArray json(const QJsonObject& o) { return QJsonDocument(o).toJson(QJsonDocument::Compact); }

WebUi::Reply error(int code, const QString& why) { return {code, "application/json", json({{"error", why}})}; }

const char* reason(int code) {
    switch (code) {
        case 200: return "OK";
        case 400: return "Bad Request";
        case 401: return "Unauthorized";
        case 404: return "Not Found";
        case 403: return "Forbidden";
        case 409: return "Conflict";
        case 405: return "Method Not Allowed";
        case 413: return "Payload Too Large";
        case 415: return "Unsupported Media Type";
        case 429: return "Too Many Requests";
        case 500: return "Internal Server Error";
        case 503: return "Service Unavailable";
        default: return "Error";
    }
}

constexpr const char* COOKIE = "qrqdelta_session";
constexpr std::size_t MAX_SESSIONS = 64;  // ponytail: past this, all are dropped; an LRU if anyone ever has that many browsers

WebUi::Reply page(int code, const char* name) {
    QFile f(QStringLiteral(":/web/") + QLatin1String(name));
    if (!f.open(QIODevice::ReadOnly)) return error(500, QStringLiteral("the page is missing from the build"));
    QByteArray html = f.readAll();
    const QByteArray product = QByteArray::fromStdString(std::string(config::NAME));
    html.replace("<title>QRQ-Delta", "<title>" + product);
    html.replace("<h1>QRQ-Delta<", "<h1>" + product + "<");
    html.replace("<!-- credit -->", product + " " QRQDELTA_VERSION ". Created and maintained by " + QByteArray::fromStdString(std::string(config::MAINTAINER)) + ".");
    // the words in the station's language, for the page's T(): escaped, so that no text ends the script
    QByteArray words = json(app::texts());
    words.replace('<', "\\u003c");
    html.replace("<html lang=\"en\">", "<html lang=\"" + app::language().toUtf8() + "\">");
    html.replace("/* texts */", "const TEXTS = " + words + ";");
    html = QByteArray::fromStdString(config::brand(html.toStdString()));
    QFile icon(QStringLiteral(":/web/qrq-delta.svg"));  // inlined, so the login page needs no open route
    if (icon.open(QIODevice::ReadOnly)) {
        const QByteArray uri = "data:image/svg+xml;base64," + icon.readAll().toBase64();
        html.replace("</title>", "</title>\n<link rel=\"icon\" type=\"image/svg+xml\" href=\"" + uri + "\">");
        html.replace("<!-- logo -->", "<img class=\"logo\" alt=\"\" src=\"" + uri + "\">");
    }
    return {code, "text/html; charset=utf-8", html};
}

QJsonArray points(const std::vector<std::complex<float>>& zs) {
    QJsonArray out;  // flat re, im, ...; 3 decimals is finer than a pixel
    for (const auto& z : zs) {
        out.append(std::round(z.real() * 1000.0) / 1000.0);
        out.append(std::round(z.imag() * 1000.0) / 1000.0);
    }
    return out;
}

}  // namespace

WebUi::WebUi(app::Args args, QSettings& store) : store_(store) {
    monitoring_ = store_.value(QStringLiteral("web/monitoring"), false).toBool();
    follow_ = store_.value(QStringLiteral("web/follow_sessions"), false).toBool();
    connect(&server_, &QTcpServer::newConnection, this, [this] {
        while (QTcpSocket* s = server_.nextPendingConnection()) {
            connect(s, &QTcpSocket::readyRead, this, [this, s] { read(s); });
            connect(s, &QTcpSocket::disconnected, s, &QObject::deleteLater);
        }
    });
    connect(&ws_, &QWebSocketServer::newConnection, this, [this] {
        while (QWebSocket* s = ws_.nextPendingConnection()) {
            s->setParent(this);
            Client& c = clients_.emplace_back(Client{s, {}});
            connect(s, &QWebSocket::textMessageReceived, this, [this, &c](const QString& m) { command(c, m); });
            connect(s, &QWebSocket::disconnected, this, [this, s] {
                clients_.remove_if([s](const Client& c) { return c.socket == s; });
                s->deleteLater();
            });
        }
    });
    auto* timer = new QTimer(this);
    connect(timer, &QTimer::timeout, this, &WebUi::poll);
    timer->start(100);
    refresh_password();
    app::set_language(store_);
    set_files(config::PROFILE == "fm" && store_.value(QLatin1String(app::FILES_KEY), true).toBool());
    restart(args);
}

WebUi::~WebUi() {
    if (files_) files_->detach();
    // before clients_ goes: a socket deleted later would report its disconnect into it
    for (Client& c : std::exchange(clients_, {})) {
        QObject::disconnect(c.socket, nullptr, this, nullptr);
        delete c.socket;
    }
}

quint16 WebUi::listen(const QHostAddress& address, quint16 port) {
    if (!server_.listen(address, port))
        throw std::runtime_error("web UI: can't listen on " + address.toString().toStdString() + ":" + std::to_string(port) + ": " +
                                 server_.errorString().toStdString());
    return server_.serverPort();
}

void WebUi::restart(const app::Args& args) {
    if (files_) files_->detach();
    keyed_ = {};
    peaks_.clear();
    station_.reset();  // stops it: PTT down, ports closed
    samples_.clear();
    error_.clear();
    station_ = std::make_unique<app::Station>(args);
    if (files_) files_->attach(*station_);
    if (const auto bad = app::check(args)) {
        error_ = qs(*bad);
    } else {
        try {
            station_->start();
        } catch (const std::exception& e) {
            error_ = qs(e.what());
            app::log_line(app::ERROR, std::string("station: ") + e.what());
        }
    }
    poll();
}

bool WebUi::refresh_password() {
    store_.sync();  // set by qrq-delta-hf-gui or --set-password: in the file, not yet in our QSettings
    const QString hash = app::web_password_hash(store_);
    if (hash != password_hash_) {
        if (!password_hash_.isEmpty()) app::log_line(app::INFO, "web UI: the password changed; every session ended");
        password_hash_ = hash;
        sessions_.clear();
        for (Client& c : clients_) c.socket->close(QWebSocketProtocol::CloseCodePolicyViolated, QStringLiteral("the password changed"));
    }
    return !password_hash_.isEmpty();
}

bool WebUi::logged_in(const QByteArray& cookie) const {
    for (const QByteArray& part : cookie.split(';')) {
        const QByteArray kv = part.trimmed();
        if (kv.startsWith(QByteArray(COOKIE) + '=') && sessions_.count(kv.mid(qsizetype(std::strlen(COOKIE)) + 1))) return true;
    }
    return false;
}

void WebUi::poll() {
    if (++ticks_ % 20 == 0) refresh_password();  // every 2 s: a WebSocket makes no requests to notice it by
    auto& s = *station_;
    if (s.failed() && s.running()) {
        s.stop();
        error_ = app::text("the engine stopped (see the log)");
    }
    s.set_monitor(monitoring_, follow_);
    for (auto& d : s.take_dumps()) dumps_.push(std::move(d));
    if (auto c = s.take_constellation()) {
        QJsonArray weights;
        for (const float w : c->weights) weights.append(std::round(w * 100.0) / 100.0);
        QJsonArray failed;
        for (const auto f : c->failed) failed.append(int(f));
        constellation_.push(QJsonObject{{"mode", qs(c->mode)}, {"tones", c->tones}, {"live", c->live}, {"lost", c->lost},
                                        {"symbols", points(c->symbols)}, {"weights", weights},
                                        {"failed", failed}, {"n_failed", c->n_failed}, {"n_cw", c->n_cw}, {"points", points(c->points)}});
    }
    const app::LinkStatus l = s.link();
    const int cap = l.state == arq::SessionState::CONNECTED ? l.cap : arq::path_cap(s.args().tx_path);
    for (const auto& b : s.take_bursts()) {
        if (b.decoded) ladder_.update(cap, b.mode);
        const QString result = b.lost           ? QStringLiteral("Lost")
                               : b.another    ? QStringLiteral("Another session")  // named by the monitor
                               : b.decoded == 0 ? QStringLiteral("Undecoded")  // none of it ours, or none of it decoded
                               : b.failed       ? QStringLiteral("Incomplete data (%1/%2)").arg(b.n_cw - b.failed).arg(b.n_cw)
                                                : QStringLiteral("OK");
        bursts_.push({{"t", double(std::chrono::duration_cast<std::chrono::milliseconds>(b.when.time_since_epoch()).count())},
                      {"from", qs(b.from)},
                      {"mode", QStringLiteral("%1 x%2").arg(qs(b.mode)).arg(b.n_cw)},
                      {"snr", b.snr_db ? QJsonValue(std::round(*b.snr_db * 10.0) / 10.0) : QJsonValue()},
                      {"result", result}});
    }

    // a waterfall row when the engine has read a new block: its spectrum as
    // bytes over the display range (RX or TX), and the input's peak (RX only)
    std::uint64_t total = 0;
    bool tx = false;
    const auto block = s.input_tail(app::SPECTRUM_N, &total, &tx);
    if (total != seen_ && block.size() >= app::SPECTRUM_N) {
        seen_ = total;
        const auto db = app::spectrum_db(block);
        const double floor = tx ? TX_DB_FLOOR : DB_FLOOR, ceil = tx ? TX_DB_CEIL : DB_CEIL;
        QByteArray bins(qsizetype(db.size()), '\0');
        for (std::size_t i = 0; i < db.size(); ++i)
            bins[qsizetype(i)] = char(std::lround(std::clamp((db[i] - floor) / (ceil - floor), 0.0, 1.0) * 255.0));
        QJsonObject row{{"tx", tx}, {"bins", QString::fromLatin1(bins.toBase64())}};
        if (!tx) {
            const double peak = app::spectrum::peak(block, config::FS / 10);
            row["peak"] = peak;  // no further back than the block: FM's is shorter than 0.1 s
            peaks_.push_back({std::chrono::steady_clock::now(), peak});
        }
        rows_.push(row);
    }

    ladder_.update(cap, l.mode);
    const auto now = std::chrono::steady_clock::now();
    if (!samples_.empty() && (l.rx_bytes < samples_.back().rx || l.tx_bytes < samples_.back().tx)) samples_.clear();  // a new connection
    samples_.push_back({now, l.rx_bytes, l.tx_bytes});
    const double window = s.args().stats_interval > 0 ? s.args().stats_interval : 60.0;
    while (!peaks_.empty() && now - peaks_.front().first > TEST_LISTEN) peaks_.pop_front();
    while (samples_.size() > 2 && std::chrono::duration<double>(now - samples_[1].t).count() >= window) samples_.pop_front();

    const QJsonObject shown = files_ && !clients_.empty() ? app::files_view(*files_, error_) : QJsonObject();
    // ponytail: every client every tick, however slow its link; drop one
    // whose bytesToWrite() keeps growing if that ever backs up
    for (Client& c : clients_) {
        if (!c.hello) continue;
        if (c.fps < 10 && c.seq.w < rows_.last) {  // as the GUI's frame timer: the newest row, once a period
            if (now < c.next_row) {
                c.seq.w = rows_.last;  // skipped
            } else {
                c.seq.w = rows_.last - 1;
                c.next_row = now + std::chrono::milliseconds(1000 / c.fps);
            }
        }
        QJsonObject o = status(c.seq, c.hex);
        if (files_ && c.files != shown) o["files"] = c.files = shown;
        c.socket->sendTextMessage(QString::fromUtf8(json(o)));
    }
}

void WebUi::command(Client& c, const QString& message) {
    const QJsonObject in = QJsonDocument::fromJson(message.toUtf8()).object();
    const QString cmd = in.value(QStringLiteral("cmd")).toString();
    const auto seq = [&](const char* k) { return std::uint64_t(std::max(0.0, in.value(QLatin1String(k)).toDouble())); };
    const bool hex = in.value(QStringLiteral("fmt")).toString() == QLatin1String("hex");
    // the GUI's choices (gui/main_window.cpp); anything else: every row
    const auto fps = [&] {
        const int f = in.value(QStringLiteral("fps")).toInt(10);
        return f == 1 || f == 2 || f == 5 ? f : 10;
    };
    if (cmd == QLatin1String("hello")) {
        c.seq = {seq("b"), seq("d"), seq("c"), seq("w")};
        c.hex = hex;
        c.fps = fps();
        c.files = {};
        c.hello = true;
    } else if (cmd == QLatin1String("fps")) {
        c.fps = fps();
        c.next_row = {};
    } else if (cmd == QLatin1String("fmt")) {
        c.hex = hex;
        c.seq.d = 0;  // every dump kept, again
    } else if (cmd == QLatin1String("abort")) {
        station_->abort_session();
    } else if (cmd == QLatin1String("sounding")) {
        station_->start_sounding(in.value(QStringLiteral("set")).toString().toStdString(),
                                 in.value(QStringLiteral("repeats")).toInt(arq::sounding::ROUNDS), in.value(QStringLiteral("unkey")).toBool());
    } else if (cmd == QLatin1String("cancel_sounding")) {
        station_->cancel_sounding();
    } else if (cmd == QLatin1String("monitor")) {
        monitoring_ = in.value(QStringLiteral("on")).toBool();
        store_.setValue(QStringLiteral("web/monitoring"), monitoring_);
        station_->set_monitor(monitoring_, follow_);
    } else if (cmd == QLatin1String("follow")) {
        follow_ = in.value(QStringLiteral("on")).toBool();
        store_.setValue(QStringLiteral("web/follow_sessions"), follow_);
        station_->set_monitor(monitoring_, follow_);
    }
}

QJsonObject WebUi::status(Seqs& seq, bool hex) const {
    // Everything after `seq`; all of it when `seq` is from before a restart of ours.
    const auto since = [](const auto& log, std::uint64_t seq, auto&& fn) {
        if (seq > log.last) seq = 0;
        QJsonArray out;
        for (const auto& [n, item] : log.items)
            if (n > seq) out.append(fn(item));
        return out;
    };
    const auto& s = *station_;
    const app::Args& a = s.args();
    QJsonObject o;

    const QString call = qs(a.mycall.value_or("NOCALL"));
    if (!s.running()) {
        o["station"] = app::text("%1: stopped: %2").arg(call, error_);
    } else {
        QStringList on;
        on << QStringLiteral("VARA %1:%2").arg(qs(a.listen)).arg(a.command_port);
        on << QStringLiteral("KISS %1:%2").arg(qs(a.listen)).arg(a.kiss_port);
        on << qs(app::audio_text(a));
        const std::string trouble = s.audio_trouble();
        o["station"] = trouble.empty() ? app::text("%1 on %2").arg(call, on.join(QStringLiteral(", "))) : QStringLiteral("%1: %2").arg(call, qs(trouble));
    }
    o["running"] = s.running();
    if constexpr (config::PROFILE == "fm") o["first_start"] = app::first_start(a, store_);  // the page opens its setup wizard
    o["call"] = call;
    o["display_hz"] = app::spectrum::DISPLAY_HZ;  // the waterfall's width: the profile's

    using arq::SessionState;
    const app::LinkStatus l = s.link();
    QJsonObject link{{"state", QString::fromLatin1(arq::state_name(l.state))},
                     {"peer", qs(l.peer)},
                     {"bw", qs(app::bw_text(l.cap))},
                     {"mode", qs(ladder_.mode())},
                     {"rx_bytes", double(l.rx_bytes)},
                     {"tx_bytes", double(l.tx_bytes)}};
    if (const auto* m = ladder_.mode().empty() ? nullptr : arq::mode(ladder_.mode())) link["mode_hz"] = std::round(arq::width_hz(*m));
    if (!samples_.empty()) {
        const double dt = std::chrono::duration<double>(samples_.back().t - samples_.front().t).count();
        const auto bps = [&](std::int64_t d) { return dt > 0 ? std::round(8.0 * double(d) / dt) : 0.0; };
        link["rx_bps"] = bps(l.rx_bytes - samples_.front().rx);
        link["tx_bps"] = bps(l.tx_bytes - samples_.front().tx);
    }
    o["link"] = link;
    QJsonArray rates;
    for (const auto& r : ladder_.rungs()) rates.append(std::round(r.bps));
    o["ladder"] = QJsonObject{{"bps", rates}, {"at", ladder_.current()}};
    o["abortable"] = s.running() && (l.state == SessionState::CONNECTING || l.state == SessionState::CONNECTED ||
                                     l.state == SessionState::DISCONNECTING);
    if (s.running() && ((a.rig_poll_interval > 0 && a.rig_model != rig::MODEL_NONE) || a.tci)) {  // TCI reports the dial unasked
        const auto hz = s.rig_frequency();
        o["dial"] = hz ? QJsonValue(*hz) : QJsonValue();
    }
    o["busy"] = s.busy();
    o["ptt"] = s.ptt();
    const app::AudioCounters c = s.counters();
    o["counters"] = QJsonObject{{"overflows", double(c.overflows)}, {"dropped", double(c.dropped)}, {"backlog_s", c.backlog_s},
                                {"late", double(c.late)},           {"underruns", double(c.underruns)},
                                {"decode_dropped", double(c.decode_dropped)}};
    o["monitoring"] = monitoring_;
    if constexpr (config::PROFILE == "hf") {  // absent: the page has no Sounding tab, nor sessions to follow
        o["follow"] = follow_;
        const auto so = s.sounding();
        o["sounding"] = QJsonObject{{"sending", so.sending && s.running()}, {"elapsed_s", so.elapsed_s}, {"total_s", so.total_s}, {"refused", qs(so.refused)}};
    }

    const auto same = [](const QJsonObject& x) { return x; };
    o["bursts"] = since(bursts_, seq.b, same);
    const auto fmt = hex ? monitor::Format::HEX : monitor::Format::TEXT;
    // every dump kept (a new client, a format change, a restart of ours): the client starts its view over
    if (seq.d == 0 || seq.d > dumps_.last) o["reset_dumps"] = true;
    o["dumps"] = since(dumps_, seq.d, [&](const monitor::Dump& d) {
        QJsonArray parts;
        for (const auto& p : monitor::render_parts(d, fmt)) parts.append(QJsonObject{{"text", qs(p.text)}, {"resent", p.resent}});
        return QJsonObject{{"tx", d.tx}, {"parts", parts}};
    });
    if (!constellation_.items.empty() && seq.c != constellation_.last) o["constellation"] = constellation_.items.back().second;
    QJsonArray rows = since(rows_, seq.w, same);
    while (rows.size() > 100) rows.removeFirst();  // a reconnect: the newest 10 s
    o["rows"] = rows;
    seq = {bursts_.last, dumps_.last, constellation_.last, rows_.last};
    o["seq"] = QJsonObject{{"b", double(seq.b)}, {"d", double(seq.d)}, {"c", double(seq.c)}, {"w", double(seq.w)}};  // for a reconnect's hello
    return o;
}

namespace {
// [id, label]: the CM108 interfaces plugged in, for PTT by GPIO.
QJsonArray cm108_list() {
    QJsonArray out;
    for (const auto& d : rig::find_cm108_devices()) out.append(QJsonArray{qs(d.id), qs(d.label())});
    return out;
}
}  // namespace

QJsonObject WebUi::settings() const {
    QJsonObject o{{"values", QJsonObject::fromVariantMap(app::settings_map(station_->args()))},
                  {"defaults", QJsonObject::fromVariantMap(app::settings_map(app::Args{}))},
                  {"log_dir_default", app::default_log_dir()},
                  {"audio_io", qs(station_->args().audio_io)},
                  {"profile", QString::fromUtf8(config::PROFILE.data(), config::PROFILE.size())},
                  {"live", QJsonArray::fromStringList(app::LIVE_SETTINGS)},  // taken without a restart (Station::update)
                  {"running", station_->running()},
                  {"language", app::language()},
                  {"files", files_ != nullptr}};
    QJsonArray languages;
    for (const app::Language& l : app::languages()) languages.append(QJsonArray{l.code, l.name, l.english});
    o["languages"] = languages;
    QJsonObject choices;
    for (const char* f : {"rig_data_bits", "rig_stop_bits", "rig_parity", "rig_handshake", "rig_dtr", "rig_rts", "ptt_method",
                          "ptt_audio", "rig_mode"}) {
        QJsonArray values;
        for (const auto& v : app::rig_choices(f)) values.append(qs(v));
        choices[QLatin1String(f)] = values;
    }
    o["choices"] = choices;
    QJsonArray inputs, outputs;
#ifdef QRQDELTA_HAVE_AUDIO
    try {
        const auto devices = app::audio_devices();
        for (const auto& d : devices.inputs) inputs.append(qs(d.name));
        for (const auto& d : devices.outputs) outputs.append(qs(d.name));
    } catch (const std::exception& e) {  // the sound server gone: the settings still open
        app::log_line(app::ERROR, e.what());
    }
#endif
    o["inputs"] = inputs;
    o["outputs"] = outputs;
    // [number, label, port type, has mic/data audio]; "None" first: PTT only
    QJsonArray models{QJsonArray{rig::MODEL_NONE, QStringLiteral("None (no CAT)"), int(rig::PortType::None), false}};
#ifdef QRQDELTA_HAVE_RIG
    for (const rig::RigModel& m : rig::list_models())
        models.append(QJsonArray{m.model, qs(m.label()), int(m.port), rig::supports_ptt_audio_source(m.model)});
#endif
    o["rig_models"] = models;
    o["cm108"] = cm108_list();
    return o;
}

WebUi::Reply WebUi::handle(const QByteArray& method, const QByteArray& target, const QByteArray& content_type, const QByteArray& cookie,
                           const QByteArray& body) {
    const qsizetype qmark = target.indexOf('?');
    const QByteArray path = qmark < 0 ? target : target.left(qmark);
    const bool api = path.startsWith("/api/");
    if (!refresh_password())
        return api ? error(503, QString::fromStdString(config::brand("no web password set: qrq-delta-hf-web --set-password"))) : page(503, "setup.html");
    const bool authed = logged_in(cookie);
    if (method == "GET") {
        if (path == "/" || path == "/index.html") return authed ? page(200, "index.html") : page(200, "login.html");
        if (!authed) return error(401, QStringLiteral("log in"));
        if (path == "/api/session") return {200, "application/json", json({{"ok", true}})};
        if (path == "/api/settings") return {200, "application/json", json(settings())};
        if (path == "/api/sounding" && config::PROFILE == "hf") {
            QJsonObject o;
            for (const char* set : {"narrow", "wide", "all"}) {
                QJsonArray seconds;
                for (int n = 1; n <= arq::sounding::MAX_ROUNDS; ++n) seconds.append(station_->sounding_seconds(set, n));
                o[QLatin1String(set)] = seconds;
            }
            return {200, "application/json", json(o)};
        }
        if (config::PROFILE == "fm") {
            if (path == "/api/setup") return setup();
            if (path == "/api/setup/test") return test();
            if (path == "/api/files/received" && files_) return received(target);
        }
        if (path == "/api/cm108") return {200, "application/json", json({{"cm108", cm108_list()}})};  // the Refresh button
        return error(404, QStringLiteral("no such page"));
    }
    if (method != "POST") return error(405, QStringLiteral("GET or POST"));
    if (path == SEND_FILE && files_) {
        if (!authed) return error(401, QStringLiteral("log in"));
        if (content_type.trimmed() != "application/octet-stream") return error(415, QStringLiteral("POST application/octet-stream"));
        return send_file(target, body);
    }
    if (!content_type.trimmed().startsWith("application/json")) return error(415, QStringLiteral("POST application/json"));
    QJsonParseError bad;
    const QJsonDocument doc = QJsonDocument::fromJson(body, &bad);
    if (!body.isEmpty() && !doc.isObject()) return error(400, bad.error ? bad.errorString() : QStringLiteral("expected a JSON object"));
    const QJsonObject in = doc.object();
    if (path == "/api/login") {
        const auto now = std::chrono::steady_clock::now();
        if (now < next_login_) return error(429, app::text("wait a second"));
        if (!app::check_web_password(store_, in.value(QStringLiteral("password")).toString())) {
            next_login_ = now + std::chrono::seconds(1);
            app::log_line(app::WARNING, "web UI: a wrong password");
            return error(401, app::text("wrong password"));
        }
        QByteArray token(32, '\0');
        QRandomGenerator::system()->fillRange(reinterpret_cast<quint32*>(token.data()), token.size() / 4);
        token = token.toHex();
        if (sessions_.size() >= MAX_SESSIONS) sessions_.clear();
        sessions_.insert(token);
        return {200, "application/json", json({{"ok", true}}),
                QByteArray("Set-Cookie: ") + COOKIE + '=' + token + "; Path=/; HttpOnly; SameSite=Strict\r\n"};
    }
    if (!authed) return error(401, QStringLiteral("log in"));
    if (path == "/api/logout") {
        for (const QByteArray& part : cookie.split(';'))
            if (part.trimmed().startsWith(QByteArray(COOKIE) + '=')) sessions_.erase(part.trimmed().mid(qsizetype(std::strlen(COOKIE)) + 1));
        return {200, "application/json", json({{"ok", true}}),
                QByteArray("Set-Cookie: ") + COOKIE + "=; Path=/; HttpOnly; SameSite=Strict; Max-Age=0\r\n"};
    }
    if (path == "/api/settings") {
        // Only the keys sent change: a command line's value stays unless edited.
        // Each must be a setting, of its type: from_settings would read "x" as port 0.
        const QJsonObject known = QJsonObject::fromVariantMap(app::settings_map(station_->args()));
        for (auto it = in.begin(); it != in.end(); ++it) {
            const QJsonValue want = known.value(it.key());
            if (want.isUndefined()) return error(400, QStringLiteral("no such setting: %1").arg(it.key()));
            if (it.value().type() != want.type()) return error(400, QStringLiteral("%1: wrong type").arg(it.key()));
            if (it.value().isDouble() && !std::isfinite(it.value().toDouble())) return error(400, QStringLiteral("%1: not a number").arg(it.key()));
        }
        const app::Args a = app::from_settings(in.toVariantMap(), station_->args());
        if (const auto why = app::check(a)) return error(400, qs(*why));
        app::save_settings(store_, a);
        app::update_log(station_->args(), a);
        if (!station_->update(a)) restart(a);  // live where it can be: sessions and clients kept
        return {200, "application/json", json({{"ok", true}, {"running", station_->running()}, {"error", error_}})};
    }
    if (path == "/api/options") {
        if (const QJsonValue l = in.value(QStringLiteral("language")); l.isString()) {
            app::set_language(l.toString());  // one nobody has is English
            store_.setValue(QLatin1String(app::LANGUAGE_KEY), app::language());
        }
        if (const QJsonValue f = in.value(QStringLiteral("files")); f.isBool() && config::PROFILE == "fm") {
            store_.setValue(QLatin1String(app::FILES_KEY), f.toBool());
            set_files(f.toBool());
        }
        return {200, "application/json", json({{"ok", true}})};
    }
    if (config::PROFILE == "fm") {
        if (path == "/api/setup") return set_up(in);
        if (path == "/api/setup/test") return start_test();
        if (path == "/api/files" && files_) return files(in);
    }
    return error(404, QStringLiteral("no such endpoint"));
}

// -- files

void WebUi::set_files(bool on) {
    if (on == (files_ != nullptr)) return;
    if (!on) {
        files_->detach();
        files_.reset();
        return;
    }
    files_ = std::make_unique<app::Files>(app::default_files_dir(store_), app::default_received_dir(store_));
    files_->my_name = [this] { return store_.value(QLatin1String(app::NAME_KEY)).toString(); };
    if (station_) {  // it takes the client only before its start()
        const app::Args a = station_->args();
        restart(a);
    }
}

WebUi::Reply WebUi::files(const QJsonObject& in) {
    const auto str = [&](const char* k) { return in.value(QLatin1String(k)).toString(); };
    const auto number = [&](const char* k) { return static_cast<std::int64_t>(std::clamp(in.value(QLatin1String(k)).toDouble(), 0.0, 1e12)); };
    const QString what = str("do");
    const auto is = [&](const char* w) { return what == QLatin1String(w); };
    const Reply ok{200, "application/json", json({{"ok", true}})};
    if (is("confirm")) return {200, "application/json", json(app::confirm_view(*files_, str("call"), str("name"), number("size"), number("small")))};
    if (is("answer")) files_->answer(in.value(QStringLiteral("accept")).toBool(), in.value(QStringLiteral("add")).toBool());
    else if (is("stop")) files_->stop();
    else if (is("again")) files_->again();
    else if (is("dismiss")) files_->dismiss();
    else if (is("forget")) files_->remove_contact(str("call"));
    else if (is("contact")) {
        const QString call = str("call").trimmed().toUpper();
        if (!files_->set_contact(call, str("name").trimmed())) return error(400, app::text("%1 isn't a callsign.").arg(call));
    } else return error(400, QStringLiteral("no such action"));
    return ok;
}

WebUi::Reply WebUi::send_file(const QByteArray& target, const QByteArray& content) {
    const QUrlQuery q(QUrl::fromEncoded(target));
    const QString to = q.queryItemValue(QStringLiteral("to"), QUrl::FullyDecoded).trimmed().toUpper();
    const QString name = q.queryItemValue(QStringLiteral("name"), QUrl::FullyDecoded);
    if (!app::Files::is_call(to)) return error(400, app::text("%1 isn't a callsign.").arg(to));
    if (name.isEmpty() || content.isEmpty()) return error(400, app::text("The file is empty."));
    if (!files_->send(to, name, content)) return error(409, app::text("The radio is busy, or another program is using it. Try again in a minute."));
    return {200, "application/json", json({{"ok", true}})};
}

WebUi::Reply WebUi::received(const QByteArray& target) {
    const QUrlQuery q(QUrl::fromEncoded(target));
    const std::int64_t id = q.queryItemValue(QStringLiteral("id")).toLongLong();
    for (const app::ReceivedFile& r : files_->received()) {
        if (r.when_ms != id) continue;
        QFile f(r.path);
        if (!f.open(QIODevice::ReadOnly)) break;
        const QByteArray content = f.readAll(), name = QUrl::toPercentEncoding(r.name);
        files_->mark_seen(r.path);
        // for the disk, never to be shown as a page of ours: it is from another station
        return {200, "application/octet-stream", content,
                "Content-Disposition: attachment; filename*=UTF-8''" + name + "\r\nX-Content-Type-Options: nosniff\r\nContent-Security-Policy: sandbox\r\n"};
    }
    return error(404, QStringLiteral("no such file"));
}

// -- the setup wizard (gui/setup_wizard.cpp's steps)

WebUi::Reply WebUi::setup() const {
    const auto saved = [&](const char* k) { return store_.value(QLatin1String(k)).toString(); };
    const app::Args& a = station_->args();
    return {200, "application/json", json({{"call", qs(a.mycall.value_or(""))}, {"name", saved(app::NAME_KEY)}, {"radio", saved(app::RADIO_KEY)}, {"flat", a.tx_path == "flat"},
                                           {"radios", app::radios_view()}, {"cable", app::cable_view(app::find_cable())}})};
}

WebUi::Reply WebUi::set_up(const QJsonObject& in) {
    const auto str = [&](const char* k) { return in.value(QLatin1String(k)).toString(); };
    if (in.contains(QLatin1String("call"))) {
        const QString call = str("call").trimmed().toUpper();
        if (!app::Files::is_call(call)) return error(400, call.isEmpty() ? app::text("Type your callsign.") : app::text("%1 isn't a callsign.").arg(call));
        store_.setValue(QLatin1String(app::NAME_KEY), str("name").trimmed());
        app::Args a = station_->args();
        a.mycall = call.toStdString();
        app::save_settings(store_, a);
        if (!station_->update(a)) restart(a);
    } else if (in.contains(QLatin1String("radio"))) {
        const app::Args a = app::set_radio(station_->args(), str("radio").toStdString(), in.value(QStringLiteral("flat")).toBool(), app::find_cable());
        app::save_settings(store_, a);
        store_.setValue(QLatin1String(app::RADIO_KEY), str("radio"));
        restart(a);
    } else if (in.value(QStringLiteral("done")).toBool()) {
        store_.setValue(QLatin1String(app::SETUP_KEY), true);
    }
    return {200, "application/json", json({{"ok", true}, {"error", error_}})};
}

WebUi::Reply WebUi::test() const {
    QJsonObject o{{"running", station_->running()}, {"tx", ""}};
    double loudest = 0;
    for (const auto& p : peaks_) loudest = std::max(loudest, p.second);
    if (!peaks_.empty()) o["sound"] = app::sound_view(loudest);
    if (keyed_.valid()) {
        if (keyed_.wait_for(std::chrono::seconds(0)) != std::future_status::ready) {
            o["tx"] = "keyed";
        } else {
            try {
                keyed_.get();
                o["tx"] = "done";
            } catch (const std::exception& e) {
                o["tx"] = "failed";
                o["why"] = QString::fromUtf8(e.what());
            }
        }
    }
    return {200, "application/json", json(o)};
}

WebUi::Reply WebUi::start_test() {
    if (!station_->running()) return error(409, app::text("the modem isn't running"));
    if (!station_->rig_open()) return error(409, app::text("the PTT port can't be opened"));
    try {
        keyed_ = station_->test_ptt(TEST_KEY_S).share();
    } catch (const std::exception& e) {
        return error(409, QString::fromUtf8(e.what()));
    }
    return {200, "application/json", json({{"ok", true}})};
}

// ponytail: one request per connection (Connection: close), no keep-alive:
// the page loads once and then lives on its WebSocket.
//
// The request is peeked at, not read, until it is whole: a WebSocket upgrade
// goes to QWebSocketServer with its handshake still unread.
void WebUi::read(QTcpSocket* s) {
    const auto respond = [s](const Reply& r) {
        s->write(QByteArray("HTTP/1.1 ") + QByteArray::number(r.code) + ' ' + reason(r.code) + "\r\nContent-Type: " + r.type +
                 "\r\nContent-Length: " + QByteArray::number(r.body.size()) +
                 "\r\nCache-Control: no-store\r\nConnection: close\r\n" + r.headers + "\r\n" + r.body);
        s->disconnectFromHost();
    };
    if (s->property("answered").toBool()) return;  // anything after a request: ignored until the close
    if (s->bytesAvailable() < s->property("whole").toLongLong()) return;  // a big one: looked at again once it is all here
    const QByteArray buf = s->peek(s->bytesAvailable());
    const auto answer = [&](const Reply& r) {
        s->setProperty("answered", true);
        respond(r);
    };
    const qsizetype end = buf.left(MAX_HEADERS).indexOf("\r\n\r\n");
    if (end < 0) return buf.size() > MAX_HEADERS ? answer(error(413, QStringLiteral("too large"))) : void();
    const QList<QByteArray> lines = buf.left(end).split('\n');
    const QList<QByteArray> request = lines.first().trimmed().split(' ');
    if (request.size() != 3) return answer(error(400, QStringLiteral("bad request line")));
    qsizetype length = 0;
    QByteArray type, host, origin, upgrade, cookie;
    for (qsizetype i = 1; i < lines.size(); ++i) {
        const qsizetype colon = lines[i].indexOf(':');
        if (colon < 0) continue;
        const QByteArray name = lines[i].left(colon).trimmed().toLower(), value = lines[i].mid(colon + 1).trimmed();
        if (name == "content-length") length = value.toLongLong();
        if (name == "content-type") type = value;
        if (name == "host") host = value;
        if (name == "origin") origin = value;
        if (name == "upgrade") upgrade = value.toLower();
        if (name == "cookie") cookie += (cookie.isEmpty() ? "" : "; ") + value;
    }
    if (upgrade == "websocket") {
        if (request[1] != "/ws") return answer(error(404, QStringLiteral("no such WebSocket")));
        // No CORS for WebSockets: any page the browser has open could connect, unless it must be ours.
        if (!origin.isEmpty() && QUrl(QString::fromLatin1(origin)).authority() != QString::fromLatin1(host))
            return answer(error(403, QStringLiteral("not from this page")));
        if (!refresh_password()) return answer(error(503, QStringLiteral("no web password set")));
        if (!logged_in(cookie)) return answer(error(401, QStringLiteral("log in")));
        QObject::disconnect(s, nullptr, this, nullptr);
        QObject::disconnect(s, &QTcpSocket::disconnected, s, &QObject::deleteLater);
        ws_.handleConnection(s);  // the QWebSocket it makes owns s from here
        return;
    }
    const bool file = files_ && request[1].startsWith(SEND_FILE) && logged_in(cookie);
    if (length < 0 || length > (file ? qsizetype(app::FileTransfer::MAX_SIZE) : MAX_REQUEST)) return answer(error(413, QStringLiteral("too large")));
    if (buf.size() < end + 4 + length) {
        s->setProperty("whole", qlonglong(end + 4 + length));
        return;
    }
    s->read(end + 4 + length);
    answer(handle(request[0], request[1], type, cookie, buf.mid(end + 4, length)));
}

}  // namespace qrqdelta::web

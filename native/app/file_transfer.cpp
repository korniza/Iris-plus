#include "app/file_transfer.hpp"

#include <QCryptographicHash>
#include <QDir>
#include <QFileInfo>
#include <QStringList>
#include <QtEndian>

#include <algorithm>
#include <cstring>
#include <utility>

#include "app/log.hpp"

namespace qrqdelta::app {

namespace {

const QByteArray MAGIC = QByteArrayLiteral("QDF1");  // both ways, once, first: "QRQ-Delta files", version 1
constexpr int HEADER = 3;      // type, length
constexpr int SHA256 = 32;
constexpr double RATE_S = 5.0;  // a transfer this old has a rate worth telling

// REFUSE and FAIL's reasons on the air.
enum Reason : std::uint8_t { R_DECLINED = 1, R_NOBODY = 2, R_TOO_BIG = 3, R_CANT_SAVE = 4, R_DAMAGED = 5 };

// At most `max` bytes of UTF-8, not cut inside a character, after its length.
QByteArray short_text(const QString& s, int max) {
    QString t = s;
    QByteArray u = t.toUtf8();
    while (u.size() > max) {
        t.chop(t.size() > 1 && t.back().isLowSurrogate() ? 2 : 1);
        u = t.toUtf8();
    }
    return QByteArray(1, static_cast<char>(u.size())) + u;
}

// The next of those at `at`, or nothing if the body ends first.
std::optional<QString> read_text(const QByteArray& b, qsizetype& at) {
    if (at >= b.size()) return std::nullopt;
    const auto n = static_cast<std::uint8_t>(b[at]);
    if (b.size() - at - 1 < n) return std::nullopt;
    const QString s = QString::fromUtf8(b.mid(at + 1, n));
    at += 1 + n;
    return s;
}

QByteArray u32(std::int64_t v) {
    QByteArray b(4, '\0');
    qToBigEndian(static_cast<quint32>(v), b.data());
    return b;
}

}  // namespace

QString safe_name(const QString& name) {
    QString s;
    for (const QChar c : name.normalized(QString::NormalizationForm_C)) {
        const auto k = c.category();
        if (k == QChar::Other_Control || k == QChar::Other_Format || k == QChar::Separator_Line || k == QChar::Separator_Paragraph) continue;
        s += QStringLiteral("/\\:*?\"<>|").contains(c) ? QLatin1Char('_') : c;
    }
    s = s.trimmed();
    while (s.startsWith(QLatin1Char('.')) || s.startsWith(QLatin1Char(' '))) s.remove(0, 1);
    while (s.endsWith(QLatin1Char('.')) || s.endsWith(QLatin1Char(' '))) s.chop(1);
    if (s.size() > FileTransfer::MAX_NAME) {
        const qsizetype dot = s.lastIndexOf(QLatin1Char('.'));
        const QString ext = dot > 0 && s.size() - dot <= 12 ? s.mid(dot) : QString();
        s = s.left(FileTransfer::MAX_NAME - ext.size()) + ext;
    }
    static const QStringList RESERVED = {"CON", "PRN", "AUX", "NUL", "COM1", "COM2", "COM3", "COM4", "COM5", "COM6", "COM7", "COM8", "COM9",
                                         "LPT1", "LPT2", "LPT3", "LPT4", "LPT5", "LPT6", "LPT7", "LPT8", "LPT9"};
    if (RESERVED.contains(s.section(QLatin1Char('.'), 0, 0).trimmed(), Qt::CaseInsensitive)) s.prepend(QLatin1Char('_'));
    return s.isEmpty() ? QStringLiteral("file") : s;
}

bool runs_when_opened(const QString& name) {
    static const QStringList RUN = {"exe", "com", "bat", "cmd", "scr", "pif", "msi", "msix", "appx", "ps1", "vbs", "vbe", "js", "jse", "wsf", "wsh", "hta",
                                    "cpl", "jar", "lnk", "url", "reg", "inf", "sh", "bash", "command", "app", "pkg", "dmg", "desktop", "appimage", "apk", "run", "py", "chm", "iso"};
    return RUN.contains(QFileInfo(name).suffix(), Qt::CaseInsensitive);
}

FileTransfer::FileTransfer(Link link, Hooks hooks, QString part_dir) : link_(std::move(link)), hooks_(std::move(hooks)), part_dir_(std::move(part_dir)) {}

bool FileTransfer::active() const {
    return state_ != State::IDLE && state_ != State::SENT && state_ != State::RECEIVED && state_ != State::FAILED;
}

double FileTransfer::bytes_per_s() const {
    const double t = now_ - began_;
    return (state_ == State::SENDING || state_ == State::RECEIVING) && t >= RATE_S ? static_cast<double>(done_ - from_) / t : 0.0;
}

void FileTransfer::set(State s) {
    state_ = s;
    since_ = now_;
    if (hooks_.changed) hooks_.changed();
}

void FileTransfer::fail(Failure f) {
    failure_ = f;
    part_.reset();  // kept on the disk: the next try goes on from there
    hang_up();
    logf(WARNING, "file transfer with %s failed (%d)", offer_.call.toStdString().c_str(), static_cast<int>(f));
    set(State::FAILED);
}

void FileTransfer::clear() {
    offer_ = {};
    saved_.clear();
    content_.clear();
    part_.reset();
    failure_ = Failure::NONE;
    stopping_ = false;
    fed_ = done_ = from_ = 0;
}

bool FileTransfer::send(const QString& my_call, const QString& my_name, const QString& to, const QString& name, const QByteArray& content) {
    if (active() || (link_up_ && !closing_) || content.isEmpty() || content.size() > MAX_SIZE) return false;
    const QByteArray kept = content;  // it may be our own content_, for another try
    const QString file = safe_name(name), call = to;
    clear();
    sending_ = true;
    my_call_ = my_call;
    my_name_ = my_name;
    content_ = kept;
    offer_ = {call, my_name, file, kept.size(), QCryptographicHash::hash(kept, QCryptographicHash::Sha256)};
    dial_wanted_ = linked();
    if (!dial_wanted_) dial();
    set(State::CALLING);
    return true;
}

void FileTransfer::dial() {
    dial_wanted_ = false;
    dialling_ = true;
    link_.command("CONNECT " + my_call_.toStdString() + " " + offer_.call.toStdString());
}

// What the modem has not sent yet is dropped first: a stop is a stop, not a wait for the buffer.
void FileTransfer::hang_up() {
    if (!linked() || closing_) return;
    closing_ = true;
    closing_since_ = now_;
    if (dialling_) return link_.command("ABORT");
    if (state_ != State::SENT && state_ != State::RECEIVED && sending_) link_.command("CLEANTXBUFFER");
    link_.command("DISCONNECT");
}

void FileTransfer::stop() {
    if (!active() || stopping_) return;
    if (state_ == State::ASKING) return answer(false);
    stopping_ = true;
    if (dial_wanted_ || !linked()) {
        dial_wanted_ = false;
        return fail(Failure::STOPPED);
    }
    hang_up();
    if (hooks_.changed) hooks_.changed();
}

void FileTransfer::dismiss() {
    if (active()) return;
    clear();
    set(State::IDLE);
}

void FileTransfer::reset() {
    const bool was = active();
    dialling_ = link_up_ = closing_ = dial_wanted_ = false;
    in_.clear();
    if (was) fail(Failure::LOST);
}

void FileTransfer::say(Message m, const QByteArray& body) {
    QByteArray b;
    if (!std::exchange(said_magic_, true)) b = MAGIC;
    b += static_cast<char>(m);
    b += static_cast<char>(body.size() >> 8);
    b += static_cast<char>(body.size() & 0xff);
    b += body;
    overhead_ += b.size();
    link_.data(b);
}

void FileTransfer::on_line(const std::string& line) {
    if (line == "WRONG" && dialling_ && !closing_) {  // the one command of ours the modem can refuse
        dialling_ = false;
        return fail(Failure::CANT_CALL);
    }
    if (line.starts_with("CONNECTED ")) {
        const QStringList w = QString::fromStdString(line).split(QLatin1Char(' '));
        if (w.size() < 3) return;
        const bool ours = dialling_;
        dialling_ = false;
        link_up_ = true;
        closing_ = heard_magic_ = said_magic_ = false;
        overhead_ = acked_ = 0;
        in_.clear();
        since_ = now_;
        if (ours && state_ == State::CALLING) {
            say(OFFER, u32(offer_.size) + offer_.sha256 + short_text(offer_.name, 250) + short_text(my_name_, 60));
            return set(State::OFFERING);
        }
        if (ours) return hang_up();  // stopped as it answered
        // a call for us: on the screen once it turns out to be a file
        if (!active()) {
            clear();
            sending_ = false;
            offer_.call = w[1];
            if (state_ != State::IDLE) set(State::IDLE);
        } else if (dial_wanted_) {  // it called first, as we waited to: they can't both be sent at once
            dial_wanted_ = false;
            fail(Failure::CANT_CALL);
        }
        return;
    }
    if (line.starts_with("DISCONNECTED")) {
        const bool called = std::exchange(dialling_, false);
        link_up_ = closing_ = false;
        in_.clear();
        if (dial_wanted_) return dial();
        if (!active()) return;
        part_.reset();
        fail(stopping_ ? Failure::STOPPED : called ? Failure::NO_ANSWER : Failure::LOST);
    }
}

void FileTransfer::on_data(const QByteArray& d) {
    if (!link_up_ || closing_) return;
    if (state_ == State::IDLE) since_ = now_;
    if (state_ == State::RECEIVING && done_ < offer_.size) return take_bytes(d);
    in_ += d;
    if (!heard_magic_) {
        const auto n = std::min(in_.size(), MAGIC.size());
        if (in_.left(n) != MAGIC.left(n)) {  // another program's: not for us
            in_.clear();
            if (active()) return fail(Failure::NOT_OURS);
            return hang_up();
        }
        if (in_.size() < MAGIC.size()) return;
        heard_magic_ = true;
        in_.remove(0, MAGIC.size());
    }
    while (link_up_ && !closing_ && in_.size() >= HEADER) {
        const auto m = static_cast<std::uint8_t>(in_[0]);
        const int n = static_cast<std::uint8_t>(in_[1]) << 8 | static_cast<std::uint8_t>(in_[2]);
        if (n > MAX_MESSAGE) {
            in_.clear();
            if (active()) return fail(Failure::NOT_OURS);
            return hang_up();
        }
        if (in_.size() < HEADER + n) return;
        const QByteArray body = in_.mid(HEADER, n);
        in_.remove(0, HEADER + n);
        hear(m, body);
        if (state_ == State::RECEIVING && done_ < offer_.size && !in_.isEmpty()) return take_bytes(std::exchange(in_, {}));
    }
}

void FileTransfer::hear(std::uint8_t m, const QByteArray& body) {
    const bool offered = sending_ && (state_ == State::OFFERING || state_ == State::WAITING);
    if (m == OFFER && !sending_ && state_ == State::IDLE) return hear_offer(body);
    if (m == WAIT && state_ == State::OFFERING) return set(State::WAITING);
    if (m == ACCEPT && offered && body.size() == 4) {
        const auto at = static_cast<std::int64_t>(qFromBigEndian<quint32>(body.constData()));
        if (at > offer_.size) return fail(Failure::NOT_OURS);
        fed_ = done_ = from_ = at;
        began_ = now_;
        set(State::SENDING);
        return feed();
    }
    if (m == DONE && state_ == State::SENDING) {
        done_ = offer_.size;
        set(State::SENT);
        return hang_up();
    }
    if ((m == REFUSE && offered) || (m == FAIL && state_ == State::SENDING)) {
        switch (body.isEmpty() ? 0 : body[0]) {
            case R_NOBODY: return fail(Failure::NOBODY_THERE);
            case R_TOO_BIG: return fail(Failure::TOO_BIG);
            case R_CANT_SAVE: return fail(Failure::CANT_SAVE);
            case R_DAMAGED: return fail(Failure::DAMAGED);
            default: return fail(m == REFUSE ? Failure::DECLINED : Failure::LOST);
        }
    }
    // anything else: a later version's, or out of turn. Skipped; the clocks end a transfer that goes nowhere.
}

void FileTransfer::hear_offer(const QByteArray& body) {
    FileOffer o;
    o.call = offer_.call;
    qsizetype at = 4 + SHA256;
    if (body.size() < at) return hang_up();
    o.size = qFromBigEndian<quint32>(body.constData());
    o.sha256 = body.mid(4, SHA256);
    const auto name = read_text(body, at);
    const auto sender = name ? read_text(body, at) : std::nullopt;
    if (!name || !sender || o.size <= 0) return hang_up();
    o.name = safe_name(*name);
    o.sender = safe_name(*sender);
    if (sender->trimmed().isEmpty()) o.sender.clear();
    offer_ = o;
    const Decision d = o.size > MAX_SIZE ? Decision::TOO_BIG : hooks_.offered ? hooks_.offered(o) : Decision::ASK;
    if (d == Decision::ACCEPT) return take();
    if (d == Decision::TOO_BIG) {  // theirs to hear; nothing for our operator
        say(REFUSE, QByteArray(1, R_TOO_BIG));
        return hang_up();
    }
    say(WAIT);
    set(State::ASKING);
}

void FileTransfer::answer(bool accept) {
    if (state_ != State::ASKING) return;
    if (accept) return take();
    say(REFUSE, QByteArray(1, R_DECLINED));
    hang_up();
    clear();
    set(State::IDLE);
}

QString FileTransfer::part_path() const {
    return part_dir_ + QStringLiteral("/%1-%2.part").arg(QString::fromLatin1(offer_.sha256.toHex())).arg(offer_.size);
}

void FileTransfer::take() {
    QDir().mkpath(part_dir_);
    part_ = std::make_unique<QFile>(part_path());
    if (!part_->open(QIODevice::ReadWrite | QIODevice::Append)) {
        say(REFUSE, QByteArray(1, R_CANT_SAVE));
        return fail(Failure::CANT_SAVE);
    }
    if (part_->size() > offer_.size) part_->resize(0);
    done_ = from_ = part_->size();
    began_ = now_;
    say(ACCEPT, u32(done_));
    set(State::RECEIVING);
    if (done_ == offer_.size) finish();
}

void FileTransfer::take_bytes(QByteArray d) {
    const auto n = std::min<std::int64_t>(d.size(), offer_.size - done_);
    if (part_->write(d.constData(), n) != n || !part_->flush()) {
        say(FAIL, QByteArray(1, R_CANT_SAVE));
        return fail(Failure::CANT_SAVE);
    }
    done_ += n;
    since_ = now_;
    if (done_ == offer_.size) finish();
}

void FileTransfer::finish() {
    const QString path = part_->fileName();
    part_->seek(0);
    QCryptographicHash h(QCryptographicHash::Sha256);
    const bool same = h.addData(part_.get()) && h.result() == offer_.sha256;
    part_.reset();
    if (!same) {
        QFile::remove(path);  // ours, and no start for another try
        say(FAIL, QByteArray(1, R_DAMAGED));
        return fail(Failure::DAMAGED);
    }
    saved_ = hooks_.save ? hooks_.save(offer_, path) : path;
    if (saved_.isEmpty()) {
        say(FAIL, QByteArray(1, R_CANT_SAVE));
        return fail(Failure::CANT_SAVE);
    }
    say(DONE);
    set(State::RECEIVED);  // the sender hangs up when it hears DONE
}

// Never the whole file at once: what the modem has can't be taken back when the operator stops it.
void FileTransfer::feed() {
    while (fed_ < offer_.size && fed_ - done_ < AHEAD) {
        const QByteArray b = content_.mid(fed_, std::min<std::int64_t>(offer_.size - fed_, 4096));
        fed_ += b.size();
        link_.data(b);
    }
}

void FileTransfer::tick(double now, std::int64_t acked) {
    now_ = now;
    if (closing_ && now - closing_since_ > CLOSE_S) {
        closing_since_ = now;
        return link_.command("ABORT");
    }
    if (!link_up_ || closing_) return;
    // on a slow channel the offer alone can take longer than REPLY_S: while bytes move, nobody is waiting
    if (acked != acked_ && state_ != State::WAITING && state_ != State::ASKING) since_ = now;
    acked_ = acked;
    const double waited = now - since_;
    switch (state_) {
        case State::SENDING: {
            const auto across = std::clamp<std::int64_t>(from_ + acked - overhead_, done_, fed_);
            if (across != done_) {
                done_ = across;
                since_ = now;
                if (hooks_.changed) hooks_.changed();
            }
            feed();
            if (waited > STALL_S) fail(Failure::LOST);
            return;
        }
        case State::OFFERING:
            if (waited > REPLY_S) fail(Failure::NOT_OURS);
            return;
        case State::WAITING:
            if (waited > ASKED_S) fail(Failure::NOBODY_THERE);
            return;
        case State::ASKING:
            if (waited <= ASK_S) return;
            say(REFUSE, QByteArray(1, R_NOBODY));
            hang_up();
            clear();
            return set(State::IDLE);
        case State::RECEIVING:
            if (waited > STALL_S) fail(Failure::LOST);
            return;
        case State::CALLING: case State::FAILED: case State::SENT: return;
        case State::IDLE: case State::RECEIVED:  // a caller that says nothing, or a sender that doesn't hang up
            if (waited > REPLY_S) hang_up();
            return;
    }
}

}  // namespace qrqdelta::app

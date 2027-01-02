#include "app/files_view.hpp"

#include <QDateTime>
#include <QJsonArray>
#include <QLocale>

#include <algorithm>
#include <cmath>

#include "app/language.hpp"

namespace qrqdelta::app {

namespace {

constexpr std::int64_t MINUTE_MS = 60 * 1000, HOUR_MS = 60 * MINUTE_MS;

QString capital(QString s) {
    if (!s.isEmpty()) s[0] = s[0].toUpper();
    return s;
}

QString heard_text(std::int64_t heard, std::int64_t now) {
    const auto ago = now - heard;
    const auto day = [](std::int64_t ms) { return QDateTime::fromMSecsSinceEpoch(ms).date(); };
    if (heard <= 0 || ago < 0 || (ago >= HOUR_MS && day(heard) != day(now))) return text("Not heard today");
    if (ago < MINUTE_MS) return text("Heard just now");
    if (ago < HOUR_MS) return text("Heard %n minutes ago", static_cast<int>(ago / MINUTE_MS));
    return text("Heard %n hours ago", static_cast<int>(ago / HOUR_MS));
}

QString left_text(double s) {
    const int m = static_cast<int>(std::lround(s / 60));
    if (s < 50) return text("Less than 1 minute left");
    if (m < 60) return text("About %n minutes left", std::max(m, 1));
    return text("About %1 and %2 left").arg(text("%n hours", m / 60), text("%n minutes", m % 60));
}

// A failed transfer: its heading, and what the operator can do about it.
void failed(QJsonObject& o, const FileTransfer& t, const QString& who) {
    using F = FileTransfer::Failure;
    const bool out = t.sending();
    QString title;
    QJsonArray notes, checks;
    const auto check = [&] {
        checks = {text("Both radios are on the same frequency."), text("QRQ-Delta is open on the other computer."), text("You can hear each other by voice.")};
    };
    switch (t.failure()) {
        case F::NO_ANSWER:
            title = text("%1 didn't answer");
            notes.append(text("The file was not sent. Check that:"));
            check();
            break;
        case F::CANT_CALL:
            title = text("Can't call %1 now");
            notes.append(text("The radio is busy, or another program is using it. Try again in a minute."));
            break;
        case F::NOT_OURS:
            title = text("%1 can't receive files");
            notes.append(text("The other station answered with another program. It needs QRQ-Delta."));
            break;
        case F::DECLINED:
            title = text("%1 refused the file");
            break;
        case F::NOBODY_THERE:
            title = text("Nobody is at %1");
            notes.append(text("The other station asked whether to receive the file, and nobody answered. Call by voice first, then try again."));
            break;
        case F::TOO_BIG:
            title = text("The file is too big");
            notes.append(text("The biggest file that can be sent is %1.").arg(size_text(FileTransfer::MAX_SIZE)));
            break;
        case F::CANT_SAVE:
            title = out ? text("%1 couldn't save the file") : text("The file couldn't be saved");
            notes.append(out ? text("The other computer may have no free space.") : text("Check that this computer has free space."));
            break;
        case F::LOST:
            title = text("Lost contact with %1");
            notes.append(out ? text("Not all of the file was sent. Try again, and it goes on from where it stopped.")
                             : text("Not all of the file arrived. When the other station sends it again, it goes on from where it stopped."));
            check();
            break;
        case F::DAMAGED:
            title = text("The file arrived damaged");
            notes.append(text("It was not kept. Send it again."));
            break;
        default:
            title = out ? text("Sending was stopped") : text("Receiving was stopped");
    }
    o["title"] = title.contains(QLatin1String("%1")) ? title.arg(who) : title;
    o["mark"] = QStringLiteral("bad");
    o["notes"] = notes;
    o["checks"] = checks;
    o["lost"] = !checks.isEmpty();  // the radio may be why: offer its test
    if (out && t.failure() != F::TOO_BIG) o["again"] = text("Try again");
}

}  // namespace

QString size_text(std::int64_t bytes) {
    const double b = static_cast<double>(bytes);
    if (bytes < 1000) return text("%1 B").arg(bytes);
    if (bytes < 999500) return text("%1 kB").arg(locale().toString(b / 1e3, 'f', 0));
    return text("%1 MB").arg(locale().toString(b / 1e6, 'f', 1));
}

QString duration_text(double s) {
    const int m = static_cast<int>(std::lround(s / 60));
    if (s < 50) return text("less than 1 minute");
    if (m < 60) return text("about %1").arg(text("%n minutes", std::max(m, 1)));
    if (m % 60 == 0 || m >= 10 * 60) return text("about %1").arg(text("%n hours", static_cast<int>(std::lround(m / 60.0))));
    return text("about %1 and %2").arg(text("%n hours", m / 60), text("%n minutes", m % 60));
}

QString when_text(std::int64_t ms, std::int64_t now_ms) {
    const QDateTime t = QDateTime::fromMSecsSinceEpoch(ms), now = QDateTime::fromMSecsSinceEpoch(now_ms);
    if (t.date() == now.date()) return locale().toString(t.time(), QStringLiteral("HH:mm"));
    if (t.date().addDays(1) == now.date()) return text("yesterday");
    return locale().toString(t.date(), t.date().year() == now.date().year() ? QStringLiteral("d MMMM") : QStringLiteral("d MMMM yyyy"));
}

// The commonest reason in plain words: the interface was left unplugged, which
// the core (audio::select_device) tells in a command line's terms.
static QString stopped_text(const QString& why) {
    if (why.isEmpty()) return text("The modem isn't running.");
    if (why.startsWith(QStringLiteral("no input device")) || why.startsWith(QStringLiteral("no output device")))
        return text("The radio's cable isn't connected. Connect it to a USB port and start QRQ-Delta again.");
    return text("The modem isn't running: %1").arg(why);
}

QJsonObject files_view(const Files& f, const QString& stopped_why) {
    using State = FileTransfer::State;
    const std::int64_t now = QDateTime::currentMSecsSinceEpoch();
    const FileTransfer& t = f.transfer();
    const Contact peer = f.contact(t.offer().call);
    const QString who = peer.title(), size = size_text(t.offer().size);

    QJsonArray stations, received;
    for (const Contact& c : f.stations())
        stations.append(QJsonObject{{"call", c.call}, {"name", c.name}, {"title", c.title()}, {"status", heard_text(c.heard_ms, now)},
                                    {"on", c.heard_ms > 0 && now - c.heard_ms < Files::HEARD_MS}, {"saved", c.saved}});
    for (const ReceivedFile& r : f.received())
        received.append(QJsonObject{{"id", static_cast<double>(r.when_ms)}, {"name", r.name}, {"path", r.path}, {"fresh", !r.seen}, {"runs", runs_when_opened(r.name)},
                                    {"about", text("From %1, %2").arg(f.contact(r.call).title(), when_text(r.when_ms, now))}});
    QJsonObject o{{"page", "home"}, {"stations", stations}, {"received", received}, {"unseen", f.unseen()}, {"percent", -1}, {"ready", false},
                  {"call", t.offer().call}};
    if (t.state() != State::IDLE) {
        o["file"] = t.offer().name;
        o["about"] = size;
        o["runs"] = runs_when_opened(t.offer().name);
        o["path"] = t.saved();
    }
    const auto progress = [&] {
        o["percent"] = t.offer().size > 0 ? static_cast<int>(100 * t.done() / t.offer().size) : 100;
        if (const auto left = f.left_s()) o["left"] = left_text(*left);
    };
    const QString ended = locale().toString(QDateTime::fromMSecsSinceEpoch(f.ended_ms()).time(), QStringLiteral("HH:mm"));
    QJsonArray notes;
#ifdef Q_OS_ANDROID
    const QString go_on = text("You can lock the phone. Sending goes on.");
#else
    const QString go_on = text("Keep the radio switched on.");
#endif
    switch (t.state()) {
        case State::IDLE: {
            const auto r = f.ready();
            o["ready"] = r == Files::Ready::YES;
            o["title"] = r == Files::Ready::YES ? text("Ready") : text("Not ready");
            o["hint"] = r == Files::Ready::NO_CALLSIGN     ? text("Enter your callsign in Settings first.")
                        : r == Files::Ready::OTHER_PROGRAM ? text("Another program is using the radio. Close it to send files from here.")
                        : r == Files::Ready::STOPPED       ? stopped_text(stopped_why)
                                                           : QString();
            break;
        }
        case State::CALLING:
        case State::OFFERING:
            o["page"] = "sending";
            o["title"] = text("Calling %1").arg(who);
            o["left"] = text("Waiting for an answer");
            notes.append(go_on);
            o["stop"] = text("Stop sending");
            break;
        case State::WAITING:
            o["page"] = "sending";
            o["title"] = text("Waiting for %1").arg(who);
            o["left"] = text("The other station has to accept the file first.");
            o["stop"] = text("Stop sending");
            break;
        case State::SENDING:
            o["page"] = "sending";
            o["title"] = text("Sending to %1").arg(who);
            progress();
            notes.append(go_on);
            o["stop"] = text("Stop sending");
            break;
        case State::SENT:
            o["page"] = "sent";
            o["title"] = text("%1 has the file").arg(who);
            o["mark"] = "ok";
            o["about"] = text("%1, sent at %2").arg(size, ended);
            break;
        case State::ASKING:
            o["page"] = "asking";
            o["title"] = text("%1 wants to send you a file").arg(t.offer().sender.isEmpty() ? who : text("%1, %2").arg(t.offer().sender, t.offer().call));
            o["about"] = text("%1, %2").arg(size, duration_text(f.estimate_s(t.offer().call, t.offer().size)));
            notes.append(text("This station isn't in your contacts."));
            o["add"] = text("Add %1 to my contacts").arg(t.offer().call);
            break;
        case State::RECEIVING:
            o["page"] = "receiving";
            o["title"] = text("%1 is sending you a file").arg(who);
            progress();
            if (peer.saved) notes.append(text("%1 is in your contacts, so the file is saved for you.").arg(who));
            o["stop"] = text("Stop receiving");
            break;
        case State::RECEIVED:
            o["page"] = "received";
            o["title"] = text("File from %1").arg(who);
            o["mark"] = "ok";
            o["about"] = text("%1, received at %2").arg(size, ended);
            if (runs_when_opened(t.offer().name)) notes.append(text("This file is a program. Open it only if you know what it is."));
            break;
        case State::FAILED:
            o["page"] = "failed";
            failed(o, t, who);
            return o;
    }
    if (t.stopping()) {
        o.remove("stop");
        o["left"] = text("Stopping\xE2\x80\xA6");
    }
    o["notes"] = notes;
    return o;
}

QJsonObject confirm_view(const Files& f, const QString& call, const QString& name, std::int64_t size, std::int64_t small) {
    const Contact c = f.contact(call);
    const QString who = c.name.isEmpty() ? call : text("%1, %2").arg(c.name, call);
    const auto about = [&](std::int64_t n) { return text("%1, %2").arg(size_text(n), duration_text(f.estimate_s(call, n))); };
    const bool photo = is_photo(name);
    QJsonObject o{{"title", text("Send to %1?").arg(who)}, {"call", call}, {"name", name}, {"warning", text("Anyone listening on the frequency can receive this file.")}};
    QJsonArray choices;
    if (photo && small > 0 && small < size) {
        o["about"] = text("Photo, %1").arg(size_text(size));
        choices.append(QJsonObject{{"text", text("Send a smaller photo")}, {"about", about(small)}, {"small", true}});
        if (size <= FileTransfer::MAX_SIZE) choices.append(QJsonObject{{"text", text("Send the original")}, {"about", about(size)}, {"small", false}});
    } else {
        o["about"] = photo ? text("Photo, %1").arg(about(size)) : capital(about(size));
        if (size > FileTransfer::MAX_SIZE) o["refused"] = text("The file is too big. The biggest file that can be sent is %1.").arg(size_text(FileTransfer::MAX_SIZE));
        if (size <= 0) o["refused"] = text("The file is empty.");
    }
    o["choices"] = choices;
    return o;
}

}  // namespace qrqdelta::app

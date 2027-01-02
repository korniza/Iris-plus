// Sending a file from one station to another (docs/files.md): app/file_transfer.* and app/files.* over a modem that
// carries everything, which the tests break as the air does; then two whole Stations over each other's audio.

#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QHostAddress>
#include <QSettings>
#include <QJsonArray>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QThread>

#include <cstdint>
#include <deque>
#include <fstream>
#include <functional>
#include <memory>
#include <random>
#include <string>
#include <utility>

#ifndef _WIN32
#include <sys/stat.h>
#endif

#include "app/file_transfer.hpp"
#include "app/files.hpp"
#include "app/files_view.hpp"
#include "app/settings.hpp"
#include "app/station.hpp"
#include "audio/audio.hpp"
#include "check.hpp"

using namespace qrqdelta;
using State = app::FileTransfer::State;
using Failure = app::FileTransfer::Failure;
using Decision = app::FileTransfer::Decision;

namespace {

QByteArray noise(int n, unsigned seed = 1) {
    std::mt19937 r(seed);
    QByteArray b(n, '\0');
    for (auto& c : b) c = static_cast<char>(r());
    return b;
}

QByteArray read_all(const QString& path) {
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray("(not there)");
}

// Two transfers and a modem between them that carries `chunk` bytes each way a step, or nothing.
struct Pair {
    struct End {
        std::unique_ptr<app::FileTransfer> t;
        std::deque<std::function<void()>> in;  // what the modem has for it: never inside its own call
        QByteArray out;
        std::int64_t acked = 0;
        QString call;
        QTemporaryDir dir;
        Decision decision = Decision::ACCEPT;
        int saves = 0;
        bool can_save = true;
    } a, b;
    bool up = false, answers = true, closing = false;
    qsizetype chunk = 1000;
    double now = 0;

    Pair() {
        make(a, b, QStringLiteral("SV1AAA"));
        make(b, a, QStringLiteral("SV1BBB"));
    }
    void make(End& e, End& other, const QString& call) {
        e.call = call;
        e.t = std::make_unique<app::FileTransfer>(
            app::FileTransfer::Link{[this, &e, &other](const std::string& line) {
                                        if (line.starts_with("CONNECT ")) {
                                            if (!answers) return;
                                            e.in.push_back([this, &e, &other] {
                                                up = true;
                                                closing = false;
                                                const auto l = "CONNECTED " + e.call.toStdString() + " " + other.call.toStdString() + " 2300";
                                                e.acked = other.acked = 0;
                                                e.out.clear(), other.out.clear();
                                                e.t->on_line(l), other.t->on_line(l);
                                            });
                                        } else if (line == "DISCONNECT") closing = true;  // what was given before it still goes
                                        else if (line == "CLEANTXBUFFER") e.out.clear();
                                        else if (line == "ABORT") drop();
                                    },
                                    [&e](const QByteArray& d) { e.out += d; }},
            app::FileTransfer::Hooks{[&e](const app::FileOffer&) { return e.decision; },
                                     [&e](const app::FileOffer& o, const QString& part) {
                                         ++e.saves;
                                         const QString to = e.dir.filePath(QString::number(e.saves) + o.name);
                                         return e.can_save && QFile::rename(part, to) ? to : QString();
                                     },
                                     {}},
            e.dir.filePath(QStringLiteral("parts")));
    }
    void drop() {
        up = closing = false;
        a.in.push_back([this] { a.t->on_line("DISCONNECTED"); });
        b.in.push_back([this] { b.t->on_line("DISCONNECTED"); });
    }
    void step() {
        now += 1;
        for (auto* e : {&a, &b})
            for (; !e->in.empty(); e->in.pop_front()) std::exchange(e->in.front(), {})();
        for (auto [from, to] : {std::pair{&a, &b}, std::pair{&b, &a}}) {
            if (!up) break;
            const QByteArray d = from->out.left(chunk);
            from->out.remove(0, d.size());
            from->acked += d.size();
            if (!d.isEmpty()) to->t->on_data(d);
        }
        if (up && closing && a.out.isEmpty() && b.out.isEmpty()) drop();
        a.t->tick(now, a.acked), b.t->tick(now, b.acked);
    }
    bool until(const std::function<bool()>& f, int steps = 2000) {
        for (int i = 0; i < steps; ++i) {
            if (f()) return true;
            step();
        }
        return f();
    }
    bool send(const QByteArray& d, const QString& name = QStringLiteral("antenna.jpg")) { return a.t->send(a.call, QStringLiteral("Νίκος"), b.call, name, d); }
    bool over() { return !a.t->active() && !b.t->active() && !a.t->linked() && !b.t->linked(); }
};

void whole_files() {
    for (const int chunk : {1, 7, 1000, 100000}) {
        Pair p;
        p.chunk = chunk;
        const QByteArray d = noise(chunk == 1 ? 900 : 70000);
        check::is_true(p.send(d), "sent");
        check::is_true(!p.send(d), "one at a time");
        check::is_true(p.until([&] { return p.over(); }, 12000), "both done and the session closed");
        check::is_true(p.a.t->state() == State::SENT && p.b.t->state() == State::RECEIVED, "sent and received");
        check::is_true(read_all(p.b.t->saved()) == d, "the same bytes");
        check::equal(p.a.t->done(), std::int64_t{d.size()}, "all of it counted");
        check::equal(p.b.t->offer().sender.toStdString(), std::string("Νίκος"), "the sender's name");
        check::equal(p.b.t->offer().call.toStdString(), std::string("SV1AAA"), "the sender's callsign");
        check::is_true(p.b.t->offer().name == QStringLiteral("antenna.jpg"), "the file's name");
        p.a.t->dismiss(), p.b.t->dismiss();
        check::is_true(p.b.t->send(p.b.call, {}, p.a.call, QStringLiteral("back.txt"), "hello") && p.until([&] { return p.over(); }) &&
                           p.a.t->state() == State::RECEIVED,
                       "and one back");
    }
    Pair p;
    check::is_true(!p.send({}) && !p.send(QByteArray(app::FileTransfer::MAX_SIZE + 1, 'x')), "nothing, and too much, refused");
}

void asking() {
    Pair p;
    p.b.decision = Decision::ASK;
    p.send(noise(3000));
    check::is_true(p.until([&] { return p.a.t->state() == State::WAITING && p.b.t->state() == State::ASKING; }), "it asks its operator, and says so");
    p.b.t->answer(true);
    check::is_true(p.until([&] { return p.over(); }) && p.a.t->state() == State::SENT, "accepted");

    Pair q;
    q.b.decision = Decision::ASK;
    q.send(noise(3000));
    q.until([&] { return q.b.t->state() == State::ASKING; });
    q.b.t->answer(false);
    check::is_true(q.until([&] { return q.over(); }) && q.a.t->failure() == Failure::DECLINED && q.b.t->state() == State::IDLE, "declined");

    Pair r;
    r.b.decision = Decision::ASK;
    r.send(noise(3000));
    check::is_true(r.until([&] { return r.over(); }) && r.a.t->failure() == Failure::NOBODY_THERE && r.b.t->state() == State::IDLE, "nobody there");

    Pair s;
    s.b.decision = Decision::TOO_BIG;
    s.send(noise(3000));
    check::is_true(s.until([&] { return s.over(); }) && s.a.t->failure() == Failure::TOO_BIG && s.b.t->state() == State::IDLE, "too big");
}

void goes_on() {
    Pair p;
    const QByteArray d = noise(60000);
    p.send(d);
    p.until([&] { return p.b.t->done() > 20000; });
    p.drop();
    check::is_true(p.until([&] { return p.over(); }) && p.a.t->failure() == Failure::LOST && p.b.t->failure() == Failure::LOST, "cut off");
    const auto had = p.b.t->done();
    const QByteArray kept = p.a.t->content();
    check::is_true(p.send(kept), "again");
    check::is_true(p.until([&] { return p.a.t->state() == State::SENDING; }) && p.a.t->done() >= had, "from where it was");
    check::is_true(p.until([&] { return p.over(); }) && read_all(p.b.t->saved()) == d, "whole");

    // a part gone bad on the disk: found out, dropped, and the next try starts over
    p.b.t->dismiss();
    p.send(noise(60000, 2));
    p.until([&] { return p.b.t->done() > 20000; });
    p.drop();
    p.until([&] { return p.over(); });
    const QDir parts(p.b.dir.filePath(QStringLiteral("parts")));
    QFile f(parts.filePath(parts.entryList(QDir::Files).value(0)));
    check::is_true(f.open(QIODevice::ReadWrite) && f.write("bad") == 3, "damaged");
    f.close();
    p.send(noise(60000, 2));
    check::is_true(p.until([&] { return p.over(); }) && p.a.t->failure() == Failure::DAMAGED && p.b.t->failure() == Failure::DAMAGED, "found damaged");
    p.send(noise(60000, 2));
    check::is_true(p.until([&] { return p.over(); }) && p.a.t->state() == State::SENT, "and sent whole");
}

void going_wrong() {
    Pair none;
    none.answers = false;
    none.send(noise(100));
    none.step();
    none.drop();  // the modem gives up calling
    check::is_true(none.until([&] { return none.over(); }) && none.a.t->failure() == Failure::NO_ANSWER, "no answer");

    Pair cant;
    cant.answers = false;
    cant.send(noise(100));
    cant.a.t->on_line("WRONG");
    check::is_true(cant.a.t->failure() == Failure::CANT_CALL, "the modem won't");

    Pair stop;
    stop.send(noise(60000));
    stop.until([&] { return stop.b.t->done() > 5000; });
    stop.a.t->stop();
    check::is_true(stop.a.t->stopping(), "stopping");
    check::is_true(stop.until([&] { return stop.over(); }, 50) && stop.a.t->failure() == Failure::STOPPED && stop.b.t->failure() == Failure::LOST, "stopped by the sender");
    stop.send(noise(60000));
    stop.until([&] { return stop.b.t->done() > 30000; });
    stop.b.t->stop();
    check::is_true(stop.until([&] { return stop.over(); }, 50) && stop.b.t->failure() == Failure::STOPPED && stop.a.t->failure() == Failure::LOST, "stopped by the receiver");

    Pair call;
    call.answers = false;
    call.send(noise(100));
    call.a.t->stop();
    check::is_true(call.until([&] { return call.over(); }, 5) && call.a.t->failure() == Failure::STOPPED, "stopped while calling");

    Pair disk;
    disk.b.can_save = false;
    disk.send(noise(3000));
    check::is_true(disk.until([&] { return disk.over(); }) && disk.a.t->failure() == Failure::CANT_SAVE && disk.b.t->failure() == Failure::CANT_SAVE, "the disk");

    // another program on either end
    Pair pat;
    pat.a.t->on_line("CONNECTED SV9ZZZ SV1AAA 2300");
    pat.up = true;
    pat.a.t->on_data("[WL2K-5.0-B2FWIHJM$]\r");
    check::is_true(pat.until([&] { return pat.over(); }) && pat.a.t->state() == State::IDLE, "another program calls: nothing on the screen");
    Pair mute;
    mute.a.t->on_line("CONNECTED SV9ZZZ SV1AAA 2300");
    mute.up = true;
    check::is_true(mute.until([&] { return mute.over(); }) && mute.a.t->state() == State::IDLE, "a caller that says nothing");
    Pair chat;
    chat.b.t = nullptr;
    chat.make(chat.b, chat.a, chat.b.call);
    chat.send(noise(100));
    chat.step();
    chat.a.t->on_data("Hello from a chat program");
    check::is_true(chat.a.t->failure() == Failure::NOT_OURS, "it answered with something else");
}

// Whatever a station sends, nothing is saved that wasn't offered whole, and nothing hangs.
void nonsense() {
    std::mt19937 r(7);
    const auto word = [&](int n) { return static_cast<int>(r() % static_cast<unsigned>(n)); };
    for (int i = 0; i < 3000; ++i) {
        Pair p;
        auto& t = *p.b.t;
        p.b.decision = i % 3 ? Decision::ACCEPT : Decision::ASK;
        t.on_line("CONNECTED SV9ZZZ SV1BBB 2300");
        p.up = true;
        QByteArray d = "QDF1";
        for (int m = 0; m < 4; ++m) {
            QByteArray body = noise(word(330), r());
            if (word(2)) body = QByteArray("\0\0\0", 3) + static_cast<char>(word(200)) + body;  // a believable size
            const int said = word(4) ? static_cast<int>(body.size()) : word(70000);
            d += static_cast<char>(word(3) ? 1 : word(9));
            d += static_cast<char>(said >> 8);
            d += static_cast<char>(said & 255);
            d += body;
        }
        while (!d.isEmpty()) {
            const auto n = 1 + word(200);
            t.on_data(d.left(n));
            d.remove(0, n);
        }
        if (i % 2) t.answer(true);
        check::equal(p.b.saves, 0, "nothing saved of nonsense");
        if (i % 100 == 0) check::is_true(p.until([&] { return !t.active() && !t.linked(); }), "and it ends");
    }
}

void names() {
    const auto safe = [](const char* s) { return app::safe_name(QString::fromUtf8(s)).toStdString(); };
    check::equal(safe("antenna.jpg"), std::string("antenna.jpg"), "a plain one");
    check::equal(safe("Πρακτικά 2027.pdf"), std::string("Πρακτικά 2027.pdf"), "Greek");
    check::equal(safe("../../etc/passwd"), std::string("_.._etc_passwd"), "no folders");
    check::equal(safe("C:\\x\\y.txt"), std::string("C__x_y.txt"), "nor Windows'");
    check::equal(safe(".bashrc"), std::string("bashrc"), "not hidden");
    check::equal(safe("NUL.txt"), std::string("_NUL.txt"), "not a device");
    check::equal(safe("a\n\tb\x01.txt"), std::string("ab.txt"), "no control characters");
    check::equal(safe("photo\u202Egpj.exe"), std::string("photogpj.exe"), "no reversed ending");
    check::equal(safe("  . . "), std::string("file"), "never empty");
    const QString longest = app::safe_name(QString(400, QLatin1Char('x')) + QStringLiteral(".jpeg"));
    check::is_true(longest.size() == app::FileTransfer::MAX_NAME && longest.endsWith(QStringLiteral(".jpeg")), "cut, its extension kept");
    check::is_true(app::runs_when_opened(QStringLiteral("a.EXE")) && app::runs_when_opened(QStringLiteral("a.jpg.bat")) && !app::runs_when_opened(QStringLiteral("a.jpg")),
                   "programs");
}

void contacts() {
    QTemporaryDir dir;
    {
        app::Files f(dir.filePath(QStringLiteral("data")), dir.filePath(QStringLiteral("rx")));
        check::is_true(f.ready() == app::Files::Ready::STOPPED, "no modem");
        // As the core says it, so that a change of its words is noticed here.
        for (const char* kind : {"input", "output"}) {
            std::string why;
            try {
                audio::select_device({}, "USB PnP Sound Device", kind);
            } catch (const std::exception& e) {
                why = e.what();
            }
            const QString hint = app::files_view(f, QString::fromStdString(why))[QStringLiteral("hint")].toString();
            check::is_true(hint.contains(QStringLiteral("cable")) && !hint.contains(QStringLiteral("list-audio")), "an unplugged interface, in plain words");
        }
        check::is_true(f.set_contact(QStringLiteral(" sv1xyz "), QStringLiteral("Νίκος ")), "added");
        check::is_true(!f.set_contact(QStringLiteral("hello"), {}) && !f.set_contact(QStringLiteral("NOCALL"), {}) && !f.set_contact({}, {}) &&
                           !f.set_contact(QStringLiteral("SV1 XYZ"), {}) && !f.set_contact(QStringLiteral("12345"), {}),
                       "not callsigns");
        f.heard(QStringLiteral("SV1XYZ-7"));
        f.heard(QStringLiteral("SV2ABC"));
        f.heard(QStringLiteral("W1AW's session"));
        const auto s = f.stations();
        check::equal(s.size(), std::size_t{2}, "the contact, and one heard");
        check::is_true(s[0].call == QStringLiteral("SV1XYZ") && s[0].saved && s[0].heard_ms > 0 && s[0].title() == QStringLiteral("Νίκος"), "the contact, heard with an SSID");
        check::is_true(s[1].call == QStringLiteral("SV2ABC") && !s[1].saved, "the other");
        check::is_true(f.set_contact(QStringLiteral("SV2ABC"), {}) && f.stations()[1].heard_ms > 0, "kept as a contact, with when it was heard");
        check::is_true(f.estimate_s(QStringLiteral("SV1XYZ"), 150000) > f.estimate_s(QStringLiteral("SV1XYZ"), 1000), "a bigger file takes longer");
        check::equal(app::files_view(f)[QStringLiteral("stations")].toArray().size(), qsizetype{2}, "told to the web page");
    }
    app::Files f(dir.filePath(QStringLiteral("data")), dir.filePath(QStringLiteral("rx")));
    check::equal(f.stations().size(), std::size_t{2}, "still there");
    f.remove_contact(QStringLiteral("SV1XYZ"));
    check::equal(f.stations().size(), std::size_t{1}, "removed");
}

bool wait_for(const std::function<bool()>& cond, int ms) {
    QElapsedTimer t;
    t.start();
    while (!cond()) {
        if (t.elapsed() > ms) return false;
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        QThread::msleep(5);
    }
    return true;
}

int free_port_triple() {
    for (int i = 0; i < 100; ++i) {
        QTcpServer a, b, c;
        if (!a.listen(QHostAddress::LocalHost, 0)) continue;
        const int p = a.serverPort();
        if (p < 65534 && b.listen(QHostAddress::LocalHost, static_cast<quint16>(p + 1)) && c.listen(QHostAddress::LocalHost, static_cast<quint16>(p + 2))) return p;
    }
    return 0;
}

#ifndef _WIN32  // named pipes
// The real modem, both ways, in real time; and a program on the command port, which takes the modem over and gives it back.
void two_stations() {
    check::current_step = "two stations";
    QTemporaryDir dir;
    app::Args args[2];
    const char* calls[] = {"SV1AAA", "SV1BBB"};
    const std::string ab = dir.filePath(QStringLiteral("ab")).toStdString(), ba = dir.filePath(QStringLiteral("ba")).toStdString();
    check::is_true(mkfifo(ab.c_str(), 0600) == 0 && mkfifo(ba.c_str(), 0600) == 0, "the air");
    std::unique_ptr<app::Files> files[2];
    std::unique_ptr<app::Station> st[2];
    for (int i = 0; i < 2; ++i) {
        args[i].mycall = calls[i];
        args[i].audio_io = "pipe:" + (i ? ab + "," + ba : ba + "," + ab);
        args[i].rig = false;
        args[i].command_port = free_port_triple();
        args[i].kiss_port = args[i].command_port + 2;
        files[i] = std::make_unique<app::Files>(dir.filePath(QStringLiteral("data%1").arg(i)), dir.filePath(QStringLiteral("rx%1").arg(i)));
        st[i] = std::make_unique<app::Station>(args[i]);
        files[i]->attach(*st[i]);
        st[i]->start();
    }
    auto &a = *files[0], &b = *files[1];
    check::is_true(wait_for([&] { return a.ready() == app::Files::Ready::YES && b.ready() == app::Files::Ready::YES; }, 5000), "both ready");
    b.set_contact(QStringLiteral("SV1AAA"), QStringLiteral("Anna"));
    const QByteArray d = noise(6000);
    check::is_true(a.send(QStringLiteral("SV1BBB"), QStringLiteral("notes.txt"), d), "sent");
    check::is_true(a.ready() == app::Files::Ready::UNDER_WAY, "one at a time");

    // a program arrives in the middle: it waits, and can't end our session
    wait_for([&] { return b.transfer().state() == State::RECEIVING; }, 60000);
    QTcpSocket pat;
    pat.connectToHost(QHostAddress::LocalHost, static_cast<quint16>(args[0].command_port));
    check::is_true(pat.waitForConnected(5000), "a program connects");
    pat.write("LISTEN ON\rDISCONNECT\r");
    QByteArray told;
    check::is_true(wait_for([&] { told += pat.readAll(); return told.contains("WRONG\r"); }, 5000) && told.contains("OK\r"), "it can't disconnect ours");

    check::is_true(wait_for([&] { return a.transfer().state() == State::SENT && b.transfer().state() == State::RECEIVED; }, 90000), "across");
    check::is_true(!b.received().empty() && read_all(b.received()[0].path) == d, "the same bytes");
    check::is_true(b.transfer().done() == d.size() && b.unseen() == 1, "counted, and new");
    check::is_true(wait_for([&] { return a.ready() == app::Files::Ready::OTHER_PROGRAM; }, 60000), "then the program has the modem");
    told += pat.readAll();
    check::is_true(!told.contains("CONNECTED"), "and heard nothing of our session");
    check::is_true(!a.send(QStringLiteral("SV1BBB"), QStringLiteral("x.txt"), d), "we don't");
    pat.disconnectFromHost();
    check::is_true(wait_for([&] { return a.ready() == app::Files::Ready::YES; }, 5000), "until it leaves");

    // the other way, to a station that has to ask; A heard B, so B is on its list
    check::is_true(!a.stations().empty() && a.stations()[0].call == QStringLiteral("SV1BBB"), "heard");
    b.dismiss();
    check::is_true(wait_for([&] { return !b.transfer().linked() && !a.transfer().linked(); }, 30000), "the first session over");
    a.dismiss();
    check::is_true(b.send(QStringLiteral("SV1AAA"), QStringLiteral("back.txt"), "hello"), "sent back");
    check::is_true(wait_for([&] { return a.transfer().state() == State::ASKING; }, 60000), "asks");
    a.answer(true, true);
    check::is_true(wait_for([&] { return b.transfer().state() == State::SENT; }, 60000), "across");
    check::is_true(!a.received().empty() && read_all(a.received()[0].path) == "hello" && a.contact(QStringLiteral("SV1BBB")).saved, "saved, and its sender a contact");

    // a stop in the middle
    wait_for([&] { return !b.transfer().linked() && !a.transfer().linked(); }, 30000);
    a.dismiss(), b.dismiss();
    check::is_true(a.send(QStringLiteral("SV1BBB"), QStringLiteral("big.bin"), noise(200000, 3)), "a long one");
    wait_for([&] { return b.transfer().done() > 2000; }, 60000);
    a.stop();
    check::is_true(wait_for([&] { return !a.transfer().linked() && !b.transfer().linked(); }, 45000), "stopped at both ends");
    check::is_true(a.transfer().failure() == Failure::STOPPED && b.transfer().failure() == Failure::LOST, "and why");
    for (int i = 0; i < 2; ++i) st[i]->stop(), check::is_true(files[i]->ready() == app::Files::Ready::STOPPED, "stopped");
}
#endif

}  // namespace

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    check::report_crashes_instead_of_prompting();
    QTemporaryDir conf;  // not the operator's own
    std::string path = conf.filePath(QStringLiteral("test.conf")).toStdString();
    char* args[] = {argv[0], const_cast<char*>("--config"), path.data()};
    app::open_config(3, args);
    names();
    whole_files();
    asking();
    goes_on();
    going_wrong();
    nonsense();
    contacts();
#ifndef _WIN32
    if (argc < 2) two_stations();  // any argument: without the real modem, which takes its time
#endif
    std::printf("%d checks, %d failures\n", check::checks, check::failures);
    return check::failures ? 1 : 0;
}

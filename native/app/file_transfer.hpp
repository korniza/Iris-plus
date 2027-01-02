// One file from one station to another over an ARQ session (docs/files.md):
// who says what, in which order, and when to give up. It is an application of
// the modem, as Ragtime or Pat is: it says the host port's commands (CONNECT,
// DISCONNECT, CLEANTXBUFFER, ABORT) and hears its lines and its data, through
// Link, and knows nothing of Station or of the screens. app/files.hpp owns
// one and puts contacts, folders and the operator around it.
//
// All of it runs on the owner's thread. Time comes in with tick().
//
// What the other station sends is never trusted: messages are bounded, a
// length is checked before it is used, the name is cleaned (safe_name), and a
// file is only handed on once its SHA-256 matches the one offered.
#pragma once

#include <QByteArray>
#include <QFile>
#include <QString>

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>

namespace qrqdelta::app {

// What a station offers to send.
struct FileOffer {
    QString call;     // who offers it, from the session
    QString sender;   // the name they gave themselves, if any
    QString name;     // the file's, cleaned
    std::int64_t size = 0;
    QByteArray sha256;
};

// A file name of a stranger's as one safe here, whatever the system: no folders, no control or direction
// characters, no leading dot, none of Windows' reserved names, MAX_NAME characters with its extension kept. Never empty.
QString safe_name(const QString& name);
// Whether opening it would run it (.exe, .bat, .apk...): the screens offer its folder, not Open.
bool runs_when_opened(const QString& name);

class FileTransfer {
public:
    static constexpr std::int64_t MAX_SIZE = 16 * 1024 * 1024;  // hours at FM's speeds; what a receiver lets a stranger fill
    static constexpr int MAX_NAME = 120;                        // characters
    static constexpr int MAX_MESSAGE = 512;                     // bytes of a message's body

    enum class State {
        IDLE,
        // sending
        CALLING,   // until the other station answers the call
        OFFERING,  // the session is up: until it answers the offer
        WAITING,   // it is asking its operator
        SENDING,
        SENT,      // it has the file, whole
        // receiving
        ASKING,    // offered to us: until answer()
        RECEIVING,
        RECEIVED,
        FAILED,    // either way: failure() says why
    };
    enum class Failure {
        NONE,
        NO_ANSWER,    // the call
        CANT_CALL,    // the modem wouldn't: not a callsign, or it is busy
        NOT_OURS,     // it answered, with another program
        DECLINED,     // its operator said no
        NOBODY_THERE, // its operator didn't answer the question
        TOO_BIG,
        CANT_SAVE,    // at the receiving station
        LOST,         // the session ended before the file did
        DAMAGED,      // it arrived, and isn't the file that was offered
        STOPPED,      // by our operator
    };
    enum class Decision { ACCEPT, ASK, TOO_BIG };

    struct Link {
        std::function<void(const std::string&)> command;  // a host port command line
        std::function<void(const QByteArray&)> data;      // bytes for the session
    };
    struct Hooks {
        // An offer: take it, or ask the operator.
        std::function<Decision(const FileOffer&)> offered;
        // A whole, checked file at `part`: moves it where received files go. The path; empty: it couldn't.
        std::function<QString(const FileOffer&, const QString& part)> save;
        std::function<void()> changed;  // the state did
    };

    // `part_dir`: where files still arriving are kept, so that one cut off goes on from there next time.
    FileTransfer(Link link, Hooks hooks, QString part_dir);

    // Calls `to` and offers the file. False, and nothing done, while another transfer is under way or for a size
    // that won't do. A session still closing is waited out first.
    bool send(const QString& my_call, const QString& my_name, const QString& to, const QString& name, const QByteArray& content);
    void answer(bool accept);  // ASKING's
    void stop();               // ours, sending or receiving
    void dismiss();            // the operator has seen SENT, RECEIVED or FAILED: IDLE

    // From the modem.
    void on_line(const std::string& line);  // CONNECTED, DISCONNECTED, WRONG...; others are ignored
    void on_data(const QByteArray& d);
    // Every quarter of a second or so. `now`: seconds, steady. `acked`: LinkStatus::tx_bytes.
    void tick(double now, std::int64_t acked);
    void reset();  // the modem stopped: no session any more

    State state() const { return state_; }
    Failure failure() const { return failure_; }
    bool sending() const { return sending_; }   // of the last transfer, over or not
    bool stopping() const { return stopping_; } // stop() was asked, the session isn't over yet
    bool active() const;                        // not IDLE, SENT, RECEIVED or FAILED
    bool linked() const { return link_up_ || dialling_; }
    const FileOffer& offer() const { return offer_; }  // `call`: the other station, both ways
    std::int64_t done() const { return done_; }        // bytes across, of offer().size
    double bytes_per_s() const;                        // this transfer's so far; 0: too early to say
    const QString& saved() const { return saved_; }    // RECEIVED: where
    // For a second try: what send() was given.
    const QByteArray& content() const { return content_; }

    // The clocks, seconds. Public for the tests and docs/files.md.
    static constexpr double REPLY_S = 60.0;    // a session up and nothing of ours heard: another program
    static constexpr double ASK_S = 150.0;     // for our operator to answer
    static constexpr double ASKED_S = 200.0;   // for theirs: theirs gives up first
    static constexpr double STALL_S = 240.0;   // nothing more of the file across (the session gives up first if the link is gone)
    static constexpr double CLOSE_S = 30.0;    // a DISCONNECT unanswered: ABORT
    static constexpr std::int64_t AHEAD = 32 * 1024;  // bytes given to the modem past what is acknowledged

private:
    enum Message : std::uint8_t { OFFER = 1, WAIT = 2, ACCEPT = 3, REFUSE = 4, DONE = 5, FAIL = 6 };
    void set(State s);
    void fail(Failure f);
    void dial();
    void hang_up();
    void say(Message m, const QByteArray& body = {});
    void hear(std::uint8_t m, const QByteArray& body);
    void hear_offer(const QByteArray& body);
    void take();  // the offer accepted: the part file, and ACCEPT
    void take_bytes(QByteArray d);
    void finish();
    void feed();
    void clear();
    QString part_path() const;

    Link link_;
    Hooks hooks_;
    QString part_dir_;
    State state_ = State::IDLE;
    Failure failure_ = Failure::NONE;
    bool sending_ = false, stopping_ = false;
    bool dialling_ = false, link_up_ = false, closing_ = false;
    bool heard_magic_ = false, said_magic_ = false;
    bool dial_wanted_ = false;  // send() while the last session was still closing
    FileOffer offer_;
    QString my_call_, my_name_, saved_;
    QByteArray content_, in_;
    std::int64_t fed_ = 0;       // of content_, given to the modem
    std::int64_t overhead_ = 0;  // bytes this session sent that aren't the file's
    std::int64_t acked_ = 0;     // tick()'s last
    std::int64_t done_ = 0, from_ = 0;  // of the file; where this session took it up
    std::unique_ptr<QFile> part_;
    double now_ = 0, since_ = 0, closing_since_ = 0, began_ = 0;
};

}  // namespace qrqdelta::app

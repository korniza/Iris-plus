// Sending and receiving files, as the screens see it (docs/files.md): the
// contacts, the stations heard, the files received, and the transfer under
// way (app/file_transfer.hpp), over a Station's own client. The three front
// ends show the same Files, in the words of app/files_view.hpp.
//
// On the owner's thread, all of it. It outlives the stations it is attached
// to: attach() each one before its start(), and detach() before it goes.
#pragma once

#include <QObject>
#include <QString>
#include <QTimer>

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "app/file_transfer.hpp"

class QSettings;

namespace qrqdelta::app {

class Station;

struct Contact {
    QString call, name;
    std::int64_t heard_ms = 0;  // since the epoch; 0: never
    double bytes_per_s = 0;     // the last file's, either way; 0: none yet
    bool saved = true;          // false: only heard, not one of the operator's contacts
    const QString& title() const { return name.isEmpty() ? call : name; }
};

struct ReceivedFile {
    QString path, name, call;
    std::int64_t size = 0, when_ms = 0;
    bool seen = false;
};

class Files : public QObject {
public:
    // `dir`: its own data (contacts, the list of received files, parts of files). `received`: where whole files go.
    Files(QString dir, QString received, QObject* parent = nullptr);
    ~Files() override;

    void attach(Station& s);  // before its start()
    void detach();            // the station is stopped, or about to be

    std::function<void()> changed;  // something files_view() says did; at most once a turn of the event loop

    std::function<QString()> my_name;  // the operator's, told with each file; none: only the callsign

    // Why nothing can be sent now.
    enum class Ready { YES, STOPPED, NO_CALLSIGN, OTHER_PROGRAM, UNDER_WAY };
    Ready ready() const;

    // -- contacts: the operator's first, by when they were last heard, then others heard in the last HEARD_MS
    static constexpr std::int64_t HEARD_MS = 60 * 60 * 1000;
    std::vector<Contact> stations() const;
    Contact contact(const QString& call) const;  // whoever it is; `saved` says if it is one of the contacts
    static bool is_call(const QString& call);    // one the modem can call
    bool set_contact(const QString& call, const QString& name);  // adds or renames; false: not a callsign
    void remove_contact(const QString& call);
    void heard(const QString& call);

    // -- sending
    bool send(const QString& to, const QString& name, const QByteArray& content);
    bool again();  // the last one that failed
    void stop() { transfer_->stop(); }
    void answer(bool accept, bool add_contact);  // to a station that isn't a contact
    void dismiss();
    double estimate_s(const QString& call, std::int64_t bytes) const;
    std::optional<double> left_s() const;  // of the transfer under way
    const FileTransfer& transfer() const { return *transfer_; }
    FileTransfer& transfer() { return *transfer_; }  // for a test, which has no station to say its lines
    std::int64_t ended_ms() const { return ended_ms_; }  // when it was sent, received or failed

    // -- received
    const std::vector<ReceivedFile>& received() const { return received_; }
    QString received_dir() const { return received_dir_; }
    void mark_seen(const QString& path);
    int unseen() const;

private:
    void load();
    void save_contacts();
    void save_received();
    void note_change();
    void transfer_changed();
    Contact* find(const QString& call);
    const Contact* find(const QString& call) const;
    QString keep(const FileOffer& o, const QString& part);  // into received_dir_

    QString dir_, received_dir_;
    Station* station_ = nullptr;
    bool has_modem_ = false, change_told_ = false;
    std::unique_ptr<FileTransfer> transfer_;
    FileTransfer::State last_ = FileTransfer::State::IDLE;
    std::vector<Contact> contacts_, heard_;
    std::vector<ReceivedFile> received_;
    QTimer timer_;
    double rate_ = 0;  // the transfer's, as last known: for the contact once it is over
    std::int64_t ended_ms_ = 0;
};

// The size a photo is shrunk to, its longer side in pixels, and the JPEG quality: about 150 kB.
inline constexpr int SMALL_PHOTO_SIDE = 1280, SMALL_PHOTO_QUALITY = 75;
// A photo worth shrinking: bigger than this.
inline constexpr std::int64_t SMALL_PHOTO_FROM = 250 * 1000;
bool is_photo(const QString& name);

QString default_files_dir(const QSettings& s);     // beside the settings
// Documents/QRQ-Delta, or the folder saved under RECEIVED_DIR_KEY; Android: the app's own storage
QString default_received_dir(const QSettings& s);
inline constexpr const char* RECEIVED_DIR_KEY = "files/received_dir";

}  // namespace qrqdelta::app

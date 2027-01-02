// The Files screen and the setup wizard, as QML sees them (docs/files.md):
// PhoneFiles over the modem's app::Files, PhoneSetup over the saved settings
// and app/radio_setup.hpp. What they say is the other front ends':
// app/files_view.hpp's description, here as a map.
//
// Nothing of Android's is in here: what needs the phone is asked of phone(),
// which main.cpp fills in (phone_host.cpp), and the desktop's test of these
// screens (tests/test_phone.cpp) with fakes.
#pragma once

#include <QByteArray>
#include <QObject>
#include <QString>
#include <QTimer>
#include <QUrl>
#include <QVariantList>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>

#include <chrono>
#include <deque>
#include <functional>
#include <future>
#include <optional>
#include <utility>

#include "app/files.hpp"
#include "app/options.hpp"
#include "app/radio_setup.hpp"
#include "app/station.hpp"

namespace qrqdelta::androidapp {

struct Phone {
    std::function<app::Files*()> files;     // null: turned off, or an HF build
    std::function<void(bool)> set_files;    // turns them on or off, and saves it
    std::function<app::Station*()> station; // null: stopped
    std::function<QString()> stopped_why;
    std::function<app::Args()> load_args;
    std::function<void(app::Args)> save_args;  // all of them, and restarts a modem that runs
    std::function<std::optional<app::Cable>()> find_cable;
    std::function<bool(const QString& path, bool open)> hand_over;  // to another app: to open, or the share sheet
    std::function<QString()> take_photo;    // the camera app: the path its picture will be at; empty: there is none
};
Phone& phone();

}  // namespace qrqdelta::androidapp

class PhoneFiles : public QObject {
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(bool available READ available CONSTANT)  // FM's
    Q_PROPERTY(bool on READ on WRITE setOn NOTIFY onChanged)
    Q_PROPERTY(QVariantMap view READ view NOTIFY changed)        // app::files_view()
    Q_PROPERTY(QVariantMap offered READ offered NOTIFY offeredChanged)  // what was chosen to be sent: app::confirm_view(), or without "call" before it is known to whom; empty: nothing

public:
    explicit PhoneFiles(QObject* parent = nullptr);
    ~PhoneFiles() override;

    bool available() const;
    bool on() const;
    void setOn(bool on);
    QVariantMap view() const { return view_; }
    QVariantMap offered() const { return offered_; }

    // A file picked, to `call` or to somebody asked for next (to()).
    Q_INVOKABLE void offer(const QUrl& file, const QString& call);
    Q_INVOKABLE void takePhoto(const QString& call);  // then offered, as the app is back in front
    Q_INVOKABLE QString to(const QString& call);      // why not; empty: done
    Q_INVOKABLE void send(bool small);
    Q_INVOKABLE void cancel();

    Q_INVOKABLE void stop();
    Q_INVOKABLE void again();
    Q_INVOKABLE void dismiss();
    Q_INVOKABLE void answer(bool accept, bool add);
    Q_INVOKABLE QString setContact(const QString& call, const QString& name);  // why not; empty: done
    Q_INVOKABLE void removeContact(const QString& call);
    Q_INVOKABLE void open(const QString& path);
    Q_INVOKABLE void share(const QString& path);

    Q_INVOKABLE void refresh();

Q_SIGNALS:
    void changed();
    void onChanged();
    void offeredChanged();
    void error(const QString& message);

private:
    void offer_file(const QString& path, const QString& name, const QString& call);
    void photo_taken();
    void hand_over(const QString& path, bool open);
    void watch();  // the files' own changes

    QVariantMap view_, offered_;
    QByteArray content_, small_;
    QString name_, photo_, photo_for_;  // photo_: where the camera app's picture will be
    QTimer timer_;  // minutes go by
};

class PhoneSetup : public QObject {
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(bool first READ first CONSTANT)          // nobody set this station up yet: begin with the wizard
    Q_PROPERTY(bool startsModem READ startsModem CONSTANT)  // set up before, and for files: the modem starts with the app
    Q_PROPERTY(QVariantList languages READ languages CONSTANT)  // {code, name, english}
    Q_PROPERTY(QString language READ language WRITE setLanguage NOTIFY languageChanged)
    Q_PROPERTY(QString call READ call NOTIFY changed)
    Q_PROPERTY(QString name READ name NOTIFY changed)
    Q_PROPERTY(QString radio READ radio NOTIFY changed)
    Q_PROPERTY(bool flat READ flat NOTIFY changed)
    Q_PROPERTY(QVariantList radios READ radios NOTIFY changed)  // app::radios_view()
    Q_PROPERTY(QVariantMap cable READ cable NOTIFY changed)     // app::cable_view()
    // The test: {running, sound: app::sound_view(), tx: "", "keyed", "done" or "failed", why}, while `testing`
    Q_PROPERTY(bool testing READ testing WRITE setTesting NOTIFY testChanged)
    Q_PROPERTY(QVariantMap test READ test NOTIFY testChanged)

public:
    explicit PhoneSetup(QObject* parent = nullptr);

    bool first() const;
    bool startsModem() const;
    QVariantList languages() const;
    QString language() const;
    void setLanguage(const QString& code);
    QString call() const;
    QString name() const;
    QString radio() const;
    bool flat() const;
    QVariantList radios() const;
    QVariantMap cable() const;
    bool testing() const { return timer_.isActive(); }
    void setTesting(bool on);
    QVariantMap test() const { return test_; }

    Q_INVOKABLE QString setCall(const QString& call, const QString& name);  // why not; empty: done
    Q_INVOKABLE void lookForCable();
    Q_INVOKABLE void setRadio(const QString& radio, bool flat);
    Q_INVOKABLE void transmit();  // for two seconds
    Q_INVOKABLE void finish();

Q_SIGNALS:
    void languageChanged();
    void changed();
    void testChanged();

private:
    void poll();

    std::optional<qrqdelta::app::Cable> cable_;
    QTimer timer_;
    QVariantMap test_;
    std::deque<std::pair<std::chrono::steady_clock::time_point, double>> peaks_;
    std::future<void> keyed_;
};

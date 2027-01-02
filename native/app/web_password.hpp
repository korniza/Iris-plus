// qrq-delta-hf-web's password: one, no user name (one station, one operator).
// Kept as a salted PBKDF2-SHA256 hash under web/password in the shared
// settings store (app::settings_store()), where qrq-delta-hf-gui's settings dialog
// and `qrq-delta-hf-web --set-password` both write it. QtCore + QtNetwork.
#pragma once

#include <QString>

class QSettings;

namespace qrqdelta::app {

bool has_web_password(QSettings& s);
// The stored hash, salt and all: it changes whenever the password is set,
// so a session can be tied to it. Empty when none is set.
QString web_password_hash(QSettings& s);
// `pw` must not be empty.
void set_web_password(QSettings& s, const QString& pw);
bool check_web_password(QSettings& s, const QString& pw);

}  // namespace qrqdelta::app

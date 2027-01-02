// A photo made small enough to send (docs/files.md). Qt Gui, which
// qrqdelta_station is not built on: the GUI and the Android app each compile
// this in; the web page shrinks in the browser.
#pragma once

#include <QByteArray>
#include <QString>

namespace qrqdelta::app {

// `content` as a JPEG of SMALL_PHOTO_SIDE pixels at most, upright, and without what the camera wrote beside the picture
// (where it was taken, for one). Empty: not a photo Qt can read, or no smaller than it was, or not worth it (SMALL_PHOTO_FROM).
QByteArray small_photo(const QString& name, const QByteArray& content);
// Its name: with .jpg, whatever it was.
QString small_photo_name(const QString& name);

}  // namespace qrqdelta::app

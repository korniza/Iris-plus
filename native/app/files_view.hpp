// What the Files page says (docs/files.md), in the program's language: one
// description for the three front ends, which draw it as the GUI, the web page
// and the phone each do. JSON, as the web page needs it; the GUI reads the
// same object, and the phone gets it as a map.
//
//   page       "home", or the transfer's: "sending", "sent", "asking", "receiving", "received", "failed"
//   title      its heading; mark: "ok", "bad" or none, before it
//   ready      home: a file can be sent now; hint: why not, and what to do
//   file, about    the file's name; "150 kB, sent at 12:41"
//   percent    of the file, or -1 for none yet
//   left       "About 1 minute left"; notes: other lines; checks: the numbered ones of a failure
//   stop, again    the words of the buttons there are, or none
//   stations   [{call, name, title, status, on, saved}]   on: heard lately
//   received   [{id, name, about, fresh, runs}]   runs: a program, which is not opened from here
//   unseen     how many of those are new
#pragma once

#include <QJsonObject>
#include <QString>

#include <cstdint>

#include "app/files.hpp"

namespace qrqdelta::app {

QJsonObject files_view(const Files& f, const QString& stopped_why = {});

// Before sending `name` to `call`: {title, name, about, warning, choices: [{text, about, small}]}. `small`: a shrunk
// photo's size in bytes, 0 for a file that isn't a photo or is small enough as it is. Too big to send: `refused`.
QJsonObject confirm_view(const Files& f, const QString& call, const QString& name, std::int64_t size, std::int64_t small = 0);

QString size_text(std::int64_t bytes);     // "150 kB", "4.2 MB"
QString duration_text(double seconds);     // "about 3 minutes"
QString when_text(std::int64_t ms, std::int64_t now_ms);  // "12:52", "yesterday", "30 December"

}  // namespace qrqdelta::app

// The first start's questions about the radio (docs/files.md), answered with
// settings: which radio, and which interface is between it and the computer.
// The operator picks the radio; the interface is found by its USB ids.
// The three front ends ask the same questions in the same words.
#pragma once

#include <QJsonArray>
#include <QJsonObject>

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "app/options.hpp"
#include "rig/cm108.hpp"
#include "rig/serial_ports.hpp"

class QSettings;

namespace qrqdelta::app {

inline constexpr const char* RADIO_KEY = "setup/radio";  // in the settings: the id picked
inline constexpr const char* SETUP_KEY = "setup/done";   // true once the wizard was finished or closed
inline constexpr const char* FILES_KEY = "files/on";     // send and receive files: on FM, unless turned off
inline constexpr const char* NAME_KEY = "files/my_name"; // the operator's, told with each file

struct RadioKind {
    const char *id, *name, *note;  // name and note in English, for text()
    bool mic, flat;                // the sockets such a radio has: a microphone's, a 9600 or data one
    int ptt_on_ms, ptt_off_ms;
};
const std::vector<RadioKind>& radio_kinds();

// The interface between the computer and the radio.
struct Cable {
    std::string name;              // "Digirig"
    std::string ptt_method;        // rts, dtr or cm108
    std::string port;              // rts, dtr: the serial port; cm108: Cm108Device::id
    bool rts_low = false;          // dtr: with RTS held low, as the AIOC keys
    std::string input, output;     // the sound devices; empty: none found that looks like one
};
// Nothing that looks like one: nullopt. More than one: the likeliest, a Digirig first.
std::optional<Cable> find_cable(const std::vector<rig::SerialPort>& ports, const std::vector<rig::Cm108Device>& cm108,
                                const std::vector<std::string>& inputs, const std::vector<std::string>& outputs);
std::optional<Cable> find_cable();  // what is plugged in now

// `a` for this radio (a RadioKind's id; unknown: the first) on this cable. `flat`: its 9600 socket, where it has both.
// With no cable the audio and PTT settings stay as they were.
Args set_radio(Args a, std::string_view radio, bool flat, const std::optional<Cable>& cable);

// -- for the screens, in the program's language
QJsonArray radios_view();                                   // [{id, name, note, sockets}]  sockets: it has both, ask which
QJsonObject cable_view(const std::optional<Cable>& cable);  // {found, text, note, name}
// The sound from the radio, by its peak (1.0 is full scale): {ok, text, note}
QJsonObject sound_view(double peak);

// Nobody has told this station its callsign or been through the wizard: start with it. FM only.
bool first_start(const Args& a, const QSettings& store);

}  // namespace qrqdelta::app

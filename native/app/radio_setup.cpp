#include "app/radio_setup.hpp"

#include <QSettings>
#include <QString>

#include <algorithm>
#include <cmath>
#include <exception>
#include <initializer_list>

#include "app/language.hpp"
#include "app/log.hpp"
#include "app/station.hpp"
#include "generated/config.hpp"
#include "rig/config.hpp"

namespace qrqdelta::app {

namespace {

// PTT delays as profiles/ has them: a D878's receive chain needs 600 ms (qrq-delta-d878uv measurements), a mobile's less.
constexpr int HANDHELD_ON_MS = 600, MOBILE_ON_MS = 300, PORT_9600_ON_MS = 200, OFF_MS = 100;

// USB ids. Digirig Mobile: a CP2102N beside a CM108-family sound chip (digirig.net). AIOC: its firmware's own pid.codes id,
// keyed by DTR with RTS low (github.com/skuep/AIOC, "PTT").
constexpr unsigned SILABS = 0x10c4, CP210X = 0xea60, PID_CODES = 0x1209, AIOC = 0x7388;

// What a USB sound interface's devices are called, likeliest first. Not plain "USB": a webcam's microphone has it too.
constexpr const char* SOUND_NAMES[] = {"All-In-One-Cable", "AIOC", "Digirig", "USB PnP Sound", "USB Audio Device", "USB Audio CODEC", "C-Media", "USB Audio", "USB Sound"};

std::string like(const std::vector<std::string>& devices, std::initializer_list<const char*> first) {
    const auto with = [&](const char* part) -> std::string {
        const auto it = std::find_if(devices.begin(), devices.end(), [&](const std::string& d) {
            return QString::fromStdString(d).contains(QLatin1String(part), Qt::CaseInsensitive);
        });
        return it == devices.end() ? std::string() : *it;
    };
    for (const char* n : first)
        if (auto d = with(n); !d.empty()) return d;
    for (const char* n : SOUND_NAMES)
        if (auto d = with(n); !d.empty()) return d;
    return {};
}

}  // namespace

const std::vector<RadioKind>& radio_kinds() {
    static const std::vector<RadioKind> KINDS = {
        {"d878uv", "AnyTone D878UV", QT_TRANSLATE_NOOP("", "Handheld"), true, false, HANDHELD_ON_MS, OFF_MS},
        {"d578uv", "AnyTone D578UV", QT_TRANSLATE_NOOP("", "Car or base"), true, false, MOBILE_ON_MS, OFF_MS},
        {"handheld", QT_TRANSLATE_NOOP("", "Another handheld"), QT_TRANSLATE_NOOP("", "Microphone and speaker jack"), true, false, HANDHELD_ON_MS, OFF_MS},
        {"mobile", QT_TRANSLATE_NOOP("", "Another car or base radio"), QT_TRANSLATE_NOOP("", "Microphone or 9600 port"), true, true, MOBILE_ON_MS, OFF_MS},
    };
    return KINDS;
}

std::optional<Cable> find_cable(const std::vector<rig::SerialPort>& ports, const std::vector<rig::Cm108Device>& cm108,
                                const std::vector<std::string>& inputs, const std::vector<std::string>& outputs) {
    const auto port = [&](auto&& is) { return std::find_if(ports.begin(), ports.end(), is); };
    const auto sound = [&](Cable c, std::initializer_list<const char*> first = {}) {
        c.input = like(inputs, first);
        c.output = like(outputs, first);
        return c;
    };
    if (const auto p = port([](const rig::SerialPort& s) { return s.vendor == PID_CODES && s.product == AIOC; }); p != ports.end())
        return sound({"AIOC", "dtr", p->device, true, {}, {}}, {"All-In-One-Cable", "AIOC"});
    const auto silabs = port([](const rig::SerialPort& s) { return s.vendor == SILABS && s.product == CP210X; });
    const bool has_sound = !cm108.empty() || !like(inputs, {}).empty();
    if (silabs != ports.end() && has_sound) return sound({"Digirig", "rts", silabs->device, false, {}, {}});
    if (!cm108.empty()) return sound({cm108.front().name.empty() ? "CM108" : cm108.front().name, "cm108", cm108.front().id, false, {}, {}});
    if (!ports.empty() && has_sound) return sound({ports.front().name.empty() ? ports.front().device : ports.front().name, "rts", ports.front().device, false, {}, {}});
    return std::nullopt;  // a serial adapter alone may be anything, a radio's programming cable too
}

std::optional<Cable> find_cable() {
    std::vector<std::string> inputs, outputs;
#ifdef QRQDELTA_HAVE_AUDIO
    try {
        const auto devices = audio_devices();
        for (const auto& d : devices.inputs) inputs.push_back(d.name);
        for (const auto& d : devices.outputs) outputs.push_back(d.name);
    } catch (const std::exception& e) {
        log_line(ERROR, e.what());
    }
#endif
    return find_cable(rig::find_serial_ports(), rig::find_cm108_devices(), inputs, outputs);
}

Args set_radio(Args a, std::string_view radio, bool flat, const std::optional<Cable>& cable) {
    const auto& kinds = radio_kinds();
    auto it = std::find_if(kinds.begin(), kinds.end(), [&](const RadioKind& k) { return k.id == radio; });
    const RadioKind& k = it == kinds.end() ? kinds.front() : *it;
    flat = k.flat && (flat || !k.mic);
    a.tx_path = flat ? "flat" : "mic";
    a.ptt_on_delay_ms = flat ? PORT_9600_ON_MS : k.ptt_on_ms;
    a.ptt_off_delay_ms = k.ptt_off_ms;
    if (!cable) {
        if (a.rig_model == rig::MODEL_NET_RIGCTL && a.rig_device.empty() && a.ptt_method == "cat") a.rig = false;  // the defaults: a rigctld nobody runs
        return a;
    }
    a.rig = true;
    a.tci = false;
    a.rig_model = rig::MODEL_NONE;
    a.ptt_method = cable->ptt_method;
    a.rig_dtr = "default";
    a.rig_rts = cable->rts_low ? "low" : "default";
    (cable->ptt_method == "cm108" ? a.cm108_device : a.ptt_device) = cable->port;
    if (!cable->input.empty()) a.input_device = cable->input;
    if (!cable->output.empty()) a.output_device = cable->output;
    return a;
}

QJsonArray radios_view() {
    QJsonArray out;
    for (const RadioKind& k : radio_kinds())
        out.append(QJsonObject{{"id", QLatin1String(k.id)}, {"name", text(k.name)}, {"note", text(k.note)}, {"sockets", k.mic && k.flat}});
    return out;
}

QJsonObject cable_view(const std::optional<Cable>& c) {
    if (!c)
        return {{"found", false}, {"text", text("No cable found")}, {"name", text("Not found")},
                {"note", text("Plug the radio's interface into a USB port, then press Look again. You can also go on, and choose it in Settings later.")}};
    const QString name = QString::fromStdString(c->name);
    return {{"found", true}, {"text", text("Cable found: %1").arg(name)}, {"name", name},
            {"note", c->input.empty() || c->output.empty() ? text("The PTT port is set for you. Choose the sound card in Settings.")
                                                           : text("The sound card and the PTT port are set for you.")}};
}

QJsonObject sound_view(double peak) {
    // the phone's level meter's (android-app/LevelMeter.qml): its green is wide on purpose
    constexpr double LOUD_DB = -3, QUIET_DB = -30, SILENT_DB = -70;
    const double db = peak > 0 ? 20 * std::log10(peak) : -200;
    if (db > LOUD_DB) return {{"ok", false}, {"text", text("Too loud")}, {"note", text("Turn the radio's volume down a little.")}};
    if (db > QUIET_DB) return {{"ok", true}, {"text", text("Level good")}, {"note", QString()}};
    if (db > SILENT_DB) return {{"ok", false}, {"text", text("Quiet")}, {"note", text("Open the squelch, or turn the radio's volume up.")}};
    return {{"ok", false}, {"text", text("No sound")}, {"note", text("Switch the radio on, open the squelch and turn its volume up.")}};
}

bool first_start(const Args& a, const QSettings& store) {
    return config::PROFILE == "fm" && !a.mycall && !store.value(QLatin1String(SETUP_KEY), false).toBool();
}

}  // namespace qrqdelta::app

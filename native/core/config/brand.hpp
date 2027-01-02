// The product's name. Text for people, paths and settings keys are written with
// the HF profile's names and pass through brand(), which makes them the FM
// profile's in an FM build. Not for names other programs read: the host port's
// VERSION reply and DATA2G command keep the original project's (host/host.hpp).
#pragma once

#include <string>
#include <string_view>
#include <utility>

#include "config/config.hpp"

namespace qrqdelta::config {

// The name alone, in titles. HF's says so: the two profiles don't hear each other.
inline constexpr std::string_view NAME = PROFILE == "fm" ? "QRQ-Delta" : "QRQ-Delta HF";

// Who makes and answers for QRQ-Delta: About, the web page, the Android app (Main.qml has it too).
inline constexpr std::string_view MAINTAINER = "SY1EKQ";

// `s`, written with HF's names, with the names this build's profile has.
inline std::string brand(std::string s) {
    if (PROFILE != "fm") return s;
    constexpr std::pair<std::string_view, std::string_view> NAMES[] = {
        {"QRQ-Delta HF", "QRQ-Delta"}, {"qrq-delta-hf-gui", "qrq-delta"}, {"qrq-delta-hf", "qrq-delta"}};
    for (const auto& [from, to] : NAMES)
        for (std::size_t at = 0; (at = s.find(from, at)) != std::string::npos; at += to.size()) s.replace(at, from.size(), to);
    return s;
}

}  // namespace qrqdelta::config

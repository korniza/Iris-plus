// The product's name. Text for people is written with Data2G's names, as
// upstream's is, and passes through brand(), which says Iris-plus. The FM
// profile's programs, settings and log files are Iris-plus's too
// (brand_files()). HF's keep upstream's names, so the text about them does.
// Not for names other programs read: the host port's VERSION reply and the
// Python module stay data2g's.
#pragma once

#include <string>
#include <string_view>
#include <utility>

#include "config/config.hpp"

namespace data2g::config {

// The name alone, in titles. HF's says so: the two profiles don't hear each other.
inline constexpr std::string_view NAME = PROFILE == "fm" ? "Iris-plus" : "Iris-plus HF";

// Who makes and answers for Iris-plus: About, the web page, the Android app (Main.qml has it too).
inline constexpr std::string_view MAINTAINER = "SY1EKQ";

inline std::string brand(std::string s) {
    if (PROFILE != "fm") {
        constexpr std::string_view FROM = "Data2G", TO = "Iris-plus";
        for (std::size_t at = 0; (at = s.find(FROM, at)) != std::string::npos;) {
            const bool folder = s.compare(at + FROM.size(), 1, "/") == 0;  // the settings': it keeps its name
            if (!folder) s.replace(at, FROM.size(), TO);
            at += folder ? FROM.size() : TO.size();
        }
        return s;
    }
    constexpr std::pair<std::string_view, std::string_view> NAMES[] = {
        {"data2g-fm.conf", "iris-plus.conf"}, {"data2g.conf", "iris-plus.conf"}, {"data2g-host", "iris-plus-host"},
        {"data2g-log", "iris-plus-log"},
        {"data2g-web", "iris-plus-web"},      {"data2g-gui", "iris-plus"},       {"Data2G", "Iris-plus"},
    };
    for (const auto& [from, to] : NAMES)
        for (std::size_t at = 0; (at = s.find(from, at)) != std::string::npos; at += to.size()) s.replace(at, from.size(), to);
    return s;
}

// For a path or a settings key: HF's stay where they are.
inline std::string brand_files(std::string s) { return PROFILE == "fm" ? brand(std::move(s)) : s; }

}  // namespace data2g::config

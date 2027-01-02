// The product's name. The FM profile ships as Iris-plus, HF as upstream's
// Data2G: text for people is written with Data2G's names, and passes through
// brand(). Not for names other programs read: the host port's VERSION reply
// and the Python module stay data2g's.
#pragma once

#include <string>
#include <string_view>
#include <utility>

#include "config/config.hpp"

namespace data2g::config {

inline std::string brand(std::string s) {
    if (PROFILE != "fm") return s;
    constexpr std::pair<std::string_view, std::string_view> NAMES[] = {
        {"data2g-fm.conf", "iris-plus.conf"}, {"data2g.conf", "iris-plus.conf"}, {"data2g-host", "iris-plus-host"},
        {"data2g-log", "iris-plus-log"},
        {"data2g-web", "iris-plus-web"},      {"data2g-gui", "iris-plus"},       {"Data2G", "Iris-plus"},
    };
    for (const auto& [from, to] : NAMES)
        for (std::size_t at = 0; (at = s.find(from, at)) != std::string::npos; at += to.size()) s.replace(at, from.size(), to);
    return s;
}

}  // namespace data2g::config

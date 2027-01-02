#include "mode_ladder.hpp"

#include <algorithm>
#include <cstddef>
#include <utility>

#include "arq/modes.hpp"

namespace qrqdelta::app {

// The burst that qrqdelta/config.py's comments and the documents state a mode's rate for (scripts/fm_ladder_screen.py BURST_S).
constexpr double RATED_BURST_S = 4.0;

double mode_bps(std::string_view name) {
    const arq::Mode* m = arq::mode(name);
    if (!m) return 0.0;
    int n = 1;
    while (n < arq::max_slots(*m) && arq::burst_seconds(*m, n + 1) <= RATED_BURST_S) ++n;
    return 8.0 * arq::payload_bytes(*m) * n / arq::burst_seconds(*m, n);
}

std::string bw_text(int cap) {
    const std::string name = arq::bw_name(std::clamp(cap, 0, 2));
    return name.find_first_not_of("0123456789") == std::string::npos ? "BW" + name : name;
}

void ModeLadder::update(int cap, const std::string& mode) {
    if (cap != cap_) {
        cap_ = cap;
        rungs_.clear();
        for (const arq::Mode* m : arq::allowed(cap))
            if (arq::selectable(*m)) rungs_.push_back({std::string(m->name), mode_bps(m->name)});
        std::stable_sort(rungs_.begin(), rungs_.end(), [](const Rung& a, const Rung& b) { return a.bps < b.bps; });
    }
    if (mode == last_) return;
    before_ = std::move(last_);
    last_ = mode;
}

int ModeLadder::find(const std::string& name) const {
    const auto it = std::find_if(rungs_.begin(), rungs_.end(), [&](const Rung& r) { return r.name == name; });
    return it == rungs_.end() ? -1 : static_cast<int>(it - rungs_.begin());
}

int ModeLadder::current() const { return std::max(find(last_), find(before_)); }

std::string ModeLadder::mode() const {
    const int i = current();
    return i < 0 ? last_ : rungs_[static_cast<std::size_t>(i)].name;
}

}  // namespace qrqdelta::app

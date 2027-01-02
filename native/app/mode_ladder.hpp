// The mode ladder on the main screens: every mode this station may use, slowest
// first, by its net rate, and the one the traffic is in. qrq-delta-hf-gui and
// qrq-delta-hf-web draw it; no Qt.
#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace qrqdelta::app {

// What the mode carries in a burst of about 4 s, in bits per second on the air: the rate the documents give.
double mode_bps(std::string_view name);  // 0: no such mode

// A session's bandwidth for the screen: "BW2300" on HF, FM's "NARROW" and "WIDE" as they are.
std::string bw_text(int cap);

class ModeLadder {
public:
    struct Rung {
        std::string name;
        double bps;
    };

    // The bandwidth cap (arq::cap_hz's) and the last burst's mode, heard or sent: once a poll, after the same for each
    // burst decoded since the last (our acknowledgment goes out at once, so a poll can miss the mode of the data).
    void update(int cap, const std::string& mode);
    const std::vector<Rung>& rungs() const { return rungs_; }
    // The index in rungs() of the mode in use, -1 for none yet. Data and its acknowledgments
    // take turns, and the acknowledgments go in slow modes: the faster of the last two.
    int current() const;
    std::string mode() const;  // its name; off the ladder, the last burst's; "" for none yet

private:
    int find(const std::string& name) const;

    int cap_ = -1;
    std::vector<Rung> rungs_;
    std::string last_, before_;
};

}  // namespace qrqdelta::app

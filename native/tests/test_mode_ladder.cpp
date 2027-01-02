// The main screens' mode ladder (app/mode_ladder.hpp): its order, its cap, and which rung is in use.
#include <cmath>
#include <cstdio>
#include <string>

#include "app/mode_ladder.hpp"
#include "arq/modes.hpp"
#include "check.hpp"
#include "generated/config.hpp"

using namespace qrqdelta;

int main() {
    check::current_step = "ladder";
    app::ModeLadder l;
    check::is_true(l.rungs().empty() && l.current() == -1, "nothing before the first update");
    std::size_t before = 0;
    for (int cap = 0; cap <= 2; ++cap) {
        l.update(cap, "");
        const auto& r = l.rungs();
        check::is_true(r.size() > before && l.current() == -1, "a wider cap, more modes; no traffic, none in use");
        before = r.size();
        for (std::size_t i = 0; i < r.size(); ++i) {
            check::is_true(r[i].bps > 0 && (i == 0 || r[i - 1].bps <= r[i].bps), r[i].name + ": a rate, slowest first");
            check::is_true(arq::width_hz(arq::mode_at(r[i].name)) <= arq::cap_hz(cap), r[i].name + " fits the cap");
        }
        std::printf("  cap %d: %zu modes, %s %.0f bps to %s %.0f bps\n", cap, r.size(), r.front().name.c_str(), r.front().bps,
                    r.back().name.c_str(), r.back().bps);
        if (config::PROFILE == "fm" && cap > 0)  // qrqdelta/config.py's comments: 12712 and 25102
            check::is_true(std::abs(r.back().bps - (cap == 1 ? 12712 : 25102)) < 1, "FM's top rate");
    }
    // data, its acknowledgment, data: the data's mode throughout
    const auto r = l.rungs();
    const int slow = 0, fast = static_cast<int>(r.size()) - 2, top = fast + 1;
    l.update(2, r[fast].name);
    check::equal(l.current(), fast, "the data's mode");
    l.update(2, r[slow].name);
    l.update(2, r[slow].name);
    check::equal(l.current(), fast, "its acknowledgment doesn't move it");
    check::equal(l.mode(), r[fast].name, "by name too");
    l.update(2, r[top].name);
    l.update(2, r[slow].name);
    check::equal(l.current(), top, "a faster mode does");
    l.update(2, r[fast].name);
    l.update(2, r[slow].name);
    check::equal(l.current(), fast, "and a slower one, a turn later");
    l.update(2, "not-a-mode");
    l.update(2, "nor-this");
    check::equal(l.current(), -1, "modes that aren't on the ladder: none");
    check::equal(l.mode(), std::string("nor-this"), "but the last one's name");
    check::equal(app::bw_text(0), std::string("BW500"), "a width in Hz");
    check::equal(app::bw_text(2), std::string(config::PROFILE == "fm" ? "WIDE" : "BW2300"), "a name of its own");
    return check::report("mode_ladder");
}

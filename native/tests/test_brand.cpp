// The product's name in text for people, and HF's files left where they are (config/brand.hpp).
#include <string>

#include "check.hpp"
#include "config/brand.hpp"

int main() {
    using namespace data2g;
    const bool fm = config::PROFILE == "fm";
    check::equal(config::brand("Data2G never keys"), std::string("QRQ-Delta never keys"), "prose, either profile");
    check::equal(std::string(config::NAME), std::string(fm ? "QRQ-Delta" : "QRQ-Delta HF"), "the title says which profile");
    check::equal(config::brand("run data2g-web --set-password"), std::string(fm ? "run qrq-delta-web --set-password" : "run data2g-web --set-password"),
                 "a program by the name it has");
    check::equal(config::brand("the config dir's Data2G/data2g.conf"), std::string(fm ? "the config dir's QRQ-Delta/qrq-delta.conf" : "the config dir's Data2G/data2g.conf"),
                 "the settings folder by the name it has");
    check::equal(config::brand_files("/Data2G/logs"), std::string(fm ? "/QRQ-Delta/logs" : "/Data2G/logs"), "HF's files don't move");
    return check::report("brand");
}

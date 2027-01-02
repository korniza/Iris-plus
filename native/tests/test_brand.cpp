// The product's names in text and paths: as written in an HF build, FM's in an FM build (config/brand.hpp).
#include <string>

#include "check.hpp"
#include "config/brand.hpp"

int main() {
    using namespace qrqdelta;
    const bool fm = config::PROFILE == "fm";
    check::equal(config::brand("QRQ-Delta never keys"), std::string("QRQ-Delta never keys"), "prose, either profile");
    check::equal(std::string(config::NAME), std::string(fm ? "QRQ-Delta" : "QRQ-Delta HF"), "the title says which profile");
    check::equal(config::brand("run qrq-delta-hf-web --set-password"), std::string(fm ? "run qrq-delta-web --set-password" : "run qrq-delta-hf-web --set-password"),
                 "a program by the name it has");
    check::equal(config::brand("the config dir's QRQ-Delta HF/qrq-delta-hf.conf"), std::string(fm ? "the config dir's QRQ-Delta/qrq-delta.conf" : "the config dir's QRQ-Delta HF/qrq-delta-hf.conf"),
                 "the settings folder by the name it has");
    check::equal(config::brand("/QRQ-Delta HF/logs"), std::string(fm ? "/QRQ-Delta/logs" : "/QRQ-Delta HF/logs"), "the folder alone");
    return check::report("brand");
}

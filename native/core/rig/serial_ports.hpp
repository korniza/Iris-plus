// The serial ports plugged in over USB, with the ids of the chip behind each,
// so that the setup wizard (app/radio_setup.hpp) can find a radio interface's
// PTT port without the operator knowing what a COM port is.
//
// Linux reads sysfs; Windows asks SetupAPI for the port class; macOS the
// IORegistry. Android has its own list (rig/android/androidrig.hpp).
// Part of qrqdelta_core, as cm108.hpp: no libhamlib.
#pragma once

#include <string>
#include <vector>

namespace qrqdelta::rig {

struct SerialPort {
    std::string device;  // what a setting saves: /dev/serial/by-id/... or /dev/ttyUSB0, COM5, /dev/cu.usbserial-10
    std::string name;    // the product, where the system says: "CP2102N USB to UART Bridge Controller"
    unsigned vendor = 0, product = 0;
};

// In a stable order. Ports that aren't USB (a PC's own COM1) are left out: nothing says what is on them.
// `sysfs` and `dev` are the mounts, for the tests; unused off Linux.
std::vector<SerialPort> find_serial_ports(const std::string& sysfs = "/sys", const std::string& dev = "/dev");

}  // namespace qrqdelta::rig

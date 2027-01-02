#include "rig/serial_ports.hpp"

#include <algorithm>
#include <string>
#include <utility>
#include <vector>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
// After windows.h, which it needs.
#include <setupapi.h>

#include <cwchar>
#elif defined(__APPLE__)
#include <CoreFoundation/CoreFoundation.h>
#include <IOKit/IOKitLib.h>
#include <IOKit/serial/IOSerialKeys.h>
#else
#include <cstddef>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <system_error>
#endif

namespace qrqdelta::rig {

namespace {
void sort(std::vector<SerialPort>& ports) {
    std::sort(ports.begin(), ports.end(), [](const SerialPort& a, const SerialPort& b) { return a.device < b.device; });
}
}  // namespace

#if defined(_WIN32)

namespace {

std::string utf8(const wchar_t* w) {
    const int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, nullptr, 0, nullptr, nullptr);
    if (n <= 1) return {};
    std::string s(static_cast<std::size_t>(n), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w, -1, s.data(), n, nullptr, nullptr);
    s.resize(static_cast<std::size_t>(n - 1));  // the terminator
    return s;
}

// A device's registry property as text: the first string of a list of them.
std::wstring property(HDEVINFO set, SP_DEVINFO_DATA& dev, DWORD which) {
    wchar_t buf[512] = {};
    if (!SetupDiGetDeviceRegistryPropertyW(set, &dev, which, nullptr, reinterpret_cast<BYTE*>(buf), sizeof buf - 2 * sizeof buf[0], nullptr)) return {};
    return buf;
}

// "USB\VID_10C4&PID_EA60&REV_0100": the four hex digits after `tag`; 0: not there.
unsigned id_after(const std::wstring& hardware, const wchar_t* tag) {
    const auto at = hardware.find(tag);
    return at == std::wstring::npos ? 0 : static_cast<unsigned>(std::wcstoul(hardware.substr(at + std::wcslen(tag), 4).c_str(), nullptr, 16));
}

}  // namespace

std::vector<SerialPort> find_serial_ports(const std::string& /*sysfs*/, const std::string& /*dev*/) {
    std::vector<SerialPort> found;
    // GUID_DEVCLASS_PORTS (devguid.h), spelled out: no extra library for one GUID
    static const GUID PORTS = {0x4d36e978, 0xe325, 0x11ce, {0xbf, 0xc1, 0x08, 0x00, 0x2b, 0xe1, 0x03, 0x18}};
    const HDEVINFO set = SetupDiGetClassDevsW(&PORTS, nullptr, nullptr, DIGCF_PRESENT);
    if (set == INVALID_HANDLE_VALUE) return found;
    SP_DEVINFO_DATA dev{};
    dev.cbSize = sizeof dev;
    for (DWORD i = 0; SetupDiEnumDeviceInfo(set, i, &dev); ++i) {
        std::wstring hardware = property(set, dev, SPDRP_HARDWAREID);
        if (hardware.find(L"VID_") == std::wstring::npos) {  // FTDI's driver: "FTDIBUS\COMPORT&VID_0403&PID_6001" has it; a PC's own port doesn't
            continue;
        }
        const HKEY key = SetupDiOpenDevRegKey(set, &dev, DICS_FLAG_GLOBAL, 0, DIREG_DEV, KEY_READ);
        if (key == INVALID_HANDLE_VALUE) continue;
        wchar_t port[64] = {};
        DWORD size = sizeof port - sizeof port[0], type = 0;
        const bool ok = RegQueryValueExW(key, L"PortName", nullptr, &type, reinterpret_cast<BYTE*>(port), &size) == ERROR_SUCCESS && type == REG_SZ;
        RegCloseKey(key);
        if (!ok || std::wcsncmp(port, L"COM", 3) != 0) continue;  // LPT ports are in the class too
        found.push_back({utf8(port), utf8(property(set, dev, SPDRP_FRIENDLYNAME).c_str()), id_after(hardware, L"VID_"), id_after(hardware, L"PID_")});
    }
    SetupDiDestroyDeviceInfoList(set);
    sort(found);
    return found;
}

#elif defined(__APPLE__)

namespace {

// A property of the service or of the USB device above it.
CFTypeRef above(io_service_t s, CFStringRef key) {
    return IORegistryEntrySearchCFProperty(s, kIOServicePlane, key, kCFAllocatorDefault, kIORegistryIterateRecursively | kIORegistryIterateParents);
}

unsigned number(io_service_t s, CFStringRef key) {
    const CFTypeRef v = above(s, key);
    int out = 0;
    if (v != nullptr && CFGetTypeID(v) == CFNumberGetTypeID()) CFNumberGetValue(static_cast<CFNumberRef>(v), kCFNumberIntType, &out);
    if (v != nullptr) CFRelease(v);
    return static_cast<unsigned>(out);
}

std::string string(io_service_t s, CFStringRef key) {
    const CFTypeRef v = above(s, key);
    char buf[512] = {};
    if (v != nullptr && CFGetTypeID(v) == CFStringGetTypeID()) CFStringGetCString(static_cast<CFStringRef>(v), buf, sizeof buf, kCFStringEncodingUTF8);
    if (v != nullptr) CFRelease(v);
    return buf;
}

}  // namespace

std::vector<SerialPort> find_serial_ports(const std::string& /*sysfs*/, const std::string& /*dev*/) {
    std::vector<SerialPort> found;
    io_iterator_t it = 0;
    if (IOServiceGetMatchingServices(MACH_PORT_NULL, IOServiceMatching(kIOSerialBSDServiceValue), &it) != KERN_SUCCESS) return found;
    while (const io_service_t s = IOIteratorNext(it)) {
        SerialPort p{string(s, CFSTR(kIOCalloutDeviceKey)), string(s, CFSTR("USB Product Name")), number(s, CFSTR("idVendor")), number(s, CFSTR("idProduct"))};
        if (!p.device.empty() && p.vendor != 0) found.push_back(std::move(p));  // not Bluetooth's or the debug console's
        IOObjectRelease(s);
    }
    IOObjectRelease(it);
    sort(found);
    return found;
}

#else

std::vector<SerialPort> find_serial_ports(const std::string& sysfs, const std::string& dev) {
    namespace fs = std::filesystem;
    std::vector<SerialPort> found;
    std::error_code ec;
    const auto line = [](const fs::path& file) {
        std::ifstream f(file);
        std::string s;
        std::getline(f, s);
        return s;
    };
    for (const auto& e : fs::directory_iterator(fs::path(sysfs) / "class" / "tty", ec)) {
        std::error_code ec2;
        fs::path at = fs::canonical(e.path() / "device", ec2);
        if (ec2) continue;  // a console, a pty: no hardware
        // up from the interface to the USB device, which has the ids
        for (int up = 0; up < 6 && at.has_relative_path(); ++up, at = at.parent_path()) {
            const std::string vendor = line(at / "idVendor");
            if (vendor.empty()) continue;
            const std::string node = e.path().filename().string();
            SerialPort p{(fs::path(dev) / node).string(), line(at / "product"), static_cast<unsigned>(std::strtoul(vendor.c_str(), nullptr, 16)),
                         static_cast<unsigned>(std::strtoul(line(at / "idProduct").c_str(), nullptr, 16))};
            // the name udev keeps for it: ttyUSB0 can be another adapter's tomorrow
            for (const auto& link : fs::directory_iterator(fs::path(dev) / "serial" / "by-id", ec2))
                if (std::error_code ec3; fs::read_symlink(link.path(), ec3).filename() == node && !ec3) p.device = link.path().string();
            found.push_back(std::move(p));
            break;
        }
    }
    sort(found);
    return found;
}

#endif

}  // namespace qrqdelta::rig

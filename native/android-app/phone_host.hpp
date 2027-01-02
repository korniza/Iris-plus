// What the Files screen and the wizard ask of Android (phone_screens.hpp's
// phone()): the modem's files and station, the USB interface plugged in, other
// apps to open or share a file with, and the camera.
#pragma once

namespace qrqdelta::androidapp {

void fill_in_phone();  // once, on Qt's thread, before the first screen

}  // namespace qrqdelta::androidapp

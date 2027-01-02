# Native QRQ-Delta: C++20 core, a headless host and a Qt Widgets GUI.
#
# See native/README.md (the layout) and docs/native-port-plan.md (its
# history). The Python package stays the normative definition of the
# on-air format; everything here is checked against it.
#
#   tools/build_native.sh --test     # configure, build, ctest, pytest --native
#
# Options:
#   QRQDELTA_BUILD_PYMODULE  pybind11 module, so pytest can drive the C++ core
#   QRQDELTA_SANITIZE        ASan + UBSan
#   QRQDELTA_BUILD_QTAUDIO   AUTO/ON/OFF: qrqdelta_audio (sound cards, either
#                          backend) and qrq-delta-audio-check
#   QRQDELTA_AUDIO_BACKEND   miniaudio (the default; vendored in third_party/,
#                          needs no Qt Multimedia) or qt (Qt Multimedia).
#                          Android always gets its own (core/audio/android/)
#   QRQDELTA_BUILD_HOST      AUTO/ON/OFF: qrq-delta-hf-host (Qt Core + Network; sound
#                          cards when qrqdelta_audio is built, PTT with RIG,
#                          TCI when Qt WebSockets is there)
#   QRQDELTA_BUILD_GUI       AUTO/ON/OFF: qrq-delta-hf-gui (Qt Widgets, Network and
#                          sound cards); ON fails naming what is missing
#   QRQDELTA_BUILD_RIG       qrqdelta_rig (libhamlib, pinned: cmake/hamlib.cmake;
#                          QRQDELTA_HAMLIB_SYSTEM=ON takes pkg-config's). OFF
#                          still builds the rig controller and PTT keyer.

cmake_minimum_required(VERSION 3.24)
# The release version (tools/bump_version.sh): x.y.z or x.y.z-(alpha|beta|rc)N.
# project() takes only the x.y.z, which is what goes where a platform wants
# numbers: the .exe's version block and the macOS bundle.
set(QRQDELTA_VERSION "1.0.1")
string(REGEX MATCH "^[0-9]+\\.[0-9]+\\.[0-9]+" _qrqdelta_version_core "${QRQDELTA_VERSION}")
project(qrqdelta_native VERSION ${_qrqdelta_version_core} LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE RelWithDebInfo CACHE STRING "" FORCE)
endif()

option(QRQDELTA_BUILD_PYMODULE "Build the pybind11 module for pytest parity runs" ON)
option(QRQDELTA_SANITIZE "Build with AddressSanitizer and UBSan" OFF)
# On for a plain configure (CI); tools/build_native.sh turns it off unless --test.
option(QRQDELTA_BUILD_TESTS "Build the ctest executables" ON)
set(QRQDELTA_BUILD_QTAUDIO "AUTO" CACHE STRING "Build sound card audio (ON/OFF/AUTO)")
set_property(CACHE QRQDELTA_BUILD_QTAUDIO PROPERTY STRINGS ON OFF AUTO)
set(QRQDELTA_AUDIO_BACKEND "miniaudio" CACHE STRING "Sound card backend (qt/miniaudio)")
set_property(CACHE QRQDELTA_AUDIO_BACKEND PROPERTY STRINGS qt miniaudio)
option(QRQDELTA_BUILD_RIG "Build libhamlib rig control" ON)
set(QRQDELTA_BUILD_HOST "AUTO" CACHE STRING "Build the qrq-delta-hf-host app (ON/OFF/AUTO)")
set_property(CACHE QRQDELTA_BUILD_HOST PROPERTY STRINGS ON OFF AUTO)
set(QRQDELTA_BUILD_GUI "AUTO" CACHE STRING "Build the qrq-delta-hf-gui app (ON/OFF/AUTO)")
set_property(CACHE QRQDELTA_BUILD_GUI PROPERTY STRINGS ON OFF AUTO)

# Parity is checked to tight tolerances; fast-math would let the optimizer
# reassociate exactly the sums being compared. No contraction either: a * b + c
# must round twice, as numpy does, even where FMA exists (Clang contracts by
# default; GCC does in GNU mode; MSVC 2022 only with /fp:contract).
if(MSVC)
  add_compile_options(/fp:precise /W4)
else()
  add_compile_options(-fno-fast-math -ffp-contract=off -Wall -Wextra)
endif()
if(CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
  # Clang turns a constructor into an alias of its base-object twin, and misses the calls in target_clones functions
  # (util/simd.hpp): undefined at link time (Clang 19 and 23, x86-64).
  add_compile_options("$<$<COMPILE_LANGUAGE:CXX>:SHELL:-Xclang -mno-constructor-aliases>")
endif()

if(QRQDELTA_SANITIZE)
  add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer -g)
  add_link_options(-fsanitize=address,undefined)
endif()
# ThreadSanitizer, for the ctests that run threads (pool, audio, engine):
#   cmake -S native -B native/build-tsan -G Ninja -DQRQDELTA_TSAN=ON -DQRQDELTA_BUILD_PYMODULE=OFF
option(QRQDELTA_TSAN "Build with ThreadSanitizer" OFF)
if(QRQDELTA_TSAN)
  add_compile_options(-fsanitize=thread -g)
  add_link_options(-fsanitize=thread)
endif()

# --- core: no Qt, no files to find at run time (tools/check_layering.py) ----
# Globbed so modules ported in parallel don't collide here. Device backends
# (core/*/qt/, core/*/android/, core/*/hamlib/, core/*/miniaudio/) are separate libraries and
# excluded.
file(GLOB_RECURSE QRQDELTA_CORE_SOURCES CONFIGURE_DEPENDS core/*.cpp)
list(FILTER QRQDELTA_CORE_SOURCES EXCLUDE REGEX "/core/[^/]+/(qt|android|hamlib|miniaudio)/")
# The rig bridge (core/rig/bridge.hpp) is POSIX sockets, and only Android needs
# it (Windows has COM ports); see bridge.cpp for why Winsock is not a header swap.
if(WIN32)
  list(FILTER QRQDELTA_CORE_SOURCES EXCLUDE REGEX "/core/rig/bridged?\\.cpp$")
endif()
# The radio service this build speaks (qrqdelta/config.py PROFILE): hf, or fm (draft).
# Another profile's tables (profiles/<p>/generated/, the files that differ from
# HF's) replace core/generated/'s same-named sources, and its headers are found
# first. Python picks the same with QRQDELTA_PROFILE.
set(QRQDELTA_PROFILE "hf" CACHE STRING "Radio service profile (hf/fm)")
set_property(CACHE QRQDELTA_PROFILE PROPERTY STRINGS hf fm)
if(NOT QRQDELTA_PROFILE STREQUAL "hf")
  set(_profile_dir "${CMAKE_CURRENT_SOURCE_DIR}/profiles/${QRQDELTA_PROFILE}")
  if(NOT EXISTS "${_profile_dir}/generated/config.hpp")
    message(FATAL_ERROR "QRQDELTA_PROFILE=${QRQDELTA_PROFILE}: no ${_profile_dir}/generated (tools/gen_native_tables.py)")
  endif()
  file(GLOB _profile_sources CONFIGURE_DEPENDS "${_profile_dir}/generated/*.cpp")
  foreach(_src ${_profile_sources})
    get_filename_component(_name "${_src}" NAME)
    list(FILTER QRQDELTA_CORE_SOURCES EXCLUDE REGEX "/core/generated/${_name}$")
  endforeach()
  list(APPEND QRQDELTA_CORE_SOURCES ${_profile_sources})
endif()
add_library(qrqdelta_core STATIC ${QRQDELTA_CORE_SOURCES})
if(NOT QRQDELTA_PROFILE STREQUAL "hf")
  target_include_directories(qrqdelta_core BEFORE PUBLIC "${_profile_dir}")
endif()
target_include_directories(qrqdelta_core PUBLIC core)
# The release version, pre-release suffix included: the host's VERSION reply and the About
# box. The .exe's version block and the macOS bundle get PROJECT_VERSION, its x.y.z.
target_compile_definitions(qrqdelta_core PUBLIC QRQDELTA_VERSION="${QRQDELTA_VERSION}")
target_include_directories(qrqdelta_core SYSTEM PUBLIC third_party/pocketfft)
find_package(Threads REQUIRED)
find_package(ZLIB)
if(NOT ZLIB_FOUND)  # Windows, Android: no system zlib
  list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")
  include(zlib)
endif()
target_link_libraries(qrqdelta_core PUBLIC Threads::Threads ZLIB::ZLIB)
# 32-bit ARM (armhf): GCC turns 64-bit std::atomic ops into libatomic calls.
include(CheckCXXSourceCompiles)
check_cxx_source_compiles("#include <atomic>
#include <cstdint>
std::atomic<std::uint64_t> x{0};
int main() { return static_cast<int>(x.fetch_add(1)); }" QRQDELTA_ATOMIC64_BUILTIN)
if(NOT QRQDELTA_ATOMIC64_BUILTIN)
  target_link_libraries(qrqdelta_core PUBLIC atomic)
endif()
# CM108 PTT off Linux keys through the OS's HID API (core/rig/cm108_win.cpp, cm108_mac.cpp).
if(WIN32)
  target_link_libraries(qrqdelta_core PUBLIC setupapi hid)
elseif(APPLE)
  target_link_libraries(qrqdelta_core PUBLIC "-framework IOKit" "-framework CoreFoundation")
endif()
set_target_properties(qrqdelta_core PROPERTIES POSITION_INDEPENDENT_CODE ON)
# GCC's -O2 cost model (-fvect-cost-model=very-cheap) leaves hot inner loops
# scalar across FEC, DSP, equalization, acquisition and the outcome model;
# Clang and MSVC vectorize them at -O2. Optimization never reassociates
# without fast-math, so the results are the same bits.
set_source_files_properties(
  core/polar/polar.cpp
  core/arq/predictor.cpp
  core/arq/phy.cpp
  core/gfldpc/gfldpc.cpp
  core/ldpc/ldpc.cpp
  core/constellation/constellation.cpp
  core/cpm/cpm.cpp
  core/front/front.cpp
  core/modem/modem.cpp
  core/modem/scattered.cpp
  core/neural/neural.cpp
  core/singlecarrier/singlecarrier.cpp
  core/equalizer/equalizer.cpp
  core/waveform/sync.cpp
  core/waveform/ofdm.cpp
  core/waveform/dsp.cpp
  core/waveform/tx_stream.cpp
  core/dsp/dsp.cpp
  core/util/linalg.cpp
  PROPERTIES
  COMPILE_OPTIONS "$<$<AND:$<CXX_COMPILER_ID:GNU>,$<NOT:$<CONFIG:Debug>>>:-O3>")

# --- device backends -----------------------------------------------------------
# qrqdelta_audio: audio/card.hpp's backend, miniaudio unless
# QRQDELTA_AUDIO_BACKEND=qt. The apps start a QCoreApplication either way (Qt
# Multimedia needs one), so Qt Core comes with it.
if(ANDROID)
  # AudioRecord/AudioTrack through JNI (core/audio/android/): the UNPROCESSED
  # source (no AGC) and USB device routing, neither of which Qt Multimedia
  # offers there. The Java half is staged into the app by android-app/.
  find_package(Qt6 6.8 COMPONENTS Core REQUIRED)
  add_library(qrqdelta_audio STATIC core/audio/android/androidaudio.cpp)
  set_target_properties(qrqdelta_audio PROPERTIES POSITION_INDEPENDENT_CODE ON)
  target_compile_definitions(qrqdelta_audio PUBLIC QRQDELTA_AUDIO_ANDROID)
  target_link_libraries(qrqdelta_audio PUBLIC qrqdelta_core Qt6::Core PRIVATE android log)
  set(QRQDELTA_ANDROID_AUDIO_JAVA_DIR "${CMAKE_CURRENT_SOURCE_DIR}/core/audio/android/java" CACHE INTERNAL "")
  # USB and Bluetooth serial for the rig (core/rig/android/), over the bridge in qrqdelta_core.
  add_library(qrqdelta_rig_android STATIC core/rig/android/androidrig.cpp)
  set_target_properties(qrqdelta_rig_android PROPERTIES POSITION_INDEPENDENT_CODE ON)
  target_link_libraries(qrqdelta_rig_android PUBLIC qrqdelta_core PRIVATE android log)
  set(QRQDELTA_ANDROID_RIG_JAVA_DIR "${CMAKE_CURRENT_SOURCE_DIR}/core/rig/android/java" CACHE INTERNAL "")
  set(QRQDELTA_ANDROID_USBSERIAL_JAVA_DIR "${CMAKE_CURRENT_SOURCE_DIR}/third_party/usb-serial-for-android/java" CACHE INTERNAL "")
  set(QRQDELTA_ANDROID_USBSERIAL_SHIM_DIR "${CMAKE_CURRENT_SOURCE_DIR}/third_party/usb-serial-for-android/shim" CACHE INTERNAL "")
  message(STATUS "Android audio and serial: ${ANDROID_ABI}")
elseif(QRQDELTA_BUILD_QTAUDIO STREQUAL "OFF")
elseif(QRQDELTA_AUDIO_BACKEND STREQUAL "miniaudio")
  # AUTO without Qt Core skips sound cards, as the qt backend does without
  # Qt Multimedia, so a core-only configure still works.
  find_package(Qt6 6.4 COMPONENTS Core QUIET)
  if(Qt6Core_FOUND)
    add_library(qrqdelta_audio STATIC core/audio/miniaudio/maaudio.cpp)
    set_target_properties(qrqdelta_audio PROPERTIES POSITION_INDEPENDENT_CODE ON)
    target_include_directories(qrqdelta_audio SYSTEM PRIVATE third_party/miniaudio)
    target_compile_definitions(qrqdelta_audio PUBLIC QRQDELTA_AUDIO_MINIAUDIO)
    target_link_libraries(qrqdelta_audio PUBLIC qrqdelta_core Qt6::Core PRIVATE ${CMAKE_DL_LIBS})
    message(STATUS "miniaudio audio")
  elseif(QRQDELTA_BUILD_QTAUDIO STREQUAL "ON")
    message(FATAL_ERROR "QRQDELTA_BUILD_QTAUDIO=ON but Qt6 Core (needed by the miniaudio backend) was not found")
  else()
    message(STATUS "Qt6 Core not found; building without sound card audio")
  endif()
elseif(NOT QRQDELTA_AUDIO_BACKEND STREQUAL "qt")
  message(FATAL_ERROR "QRQDELTA_AUDIO_BACKEND=${QRQDELTA_AUDIO_BACKEND}: want qt or miniaudio")
else()
  find_package(Qt6 6.4 COMPONENTS Core Multimedia QUIET)
  if(Qt6Multimedia_FOUND)
    add_library(qrqdelta_audio STATIC core/audio/qt/qtaudio.cpp)
    set_target_properties(qrqdelta_audio PROPERTIES POSITION_INDEPENDENT_CODE ON)
    target_link_libraries(qrqdelta_audio PUBLIC qrqdelta_core Qt6::Core Qt6::Multimedia)
    message(STATUS "Qt Multimedia audio: ${Qt6_VERSION}")
  elseif(QRQDELTA_BUILD_QTAUDIO STREQUAL "ON")
    message(FATAL_ERROR "QRQDELTA_BUILD_QTAUDIO=ON but Qt6 Multimedia was not found")
  else()
    message(STATUS "Qt6 Multimedia not found; building without sound card audio")
  endif()
endif()
if(QRQDELTA_BUILD_RIG)
  list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")
  include(hamlib)
  add_library(qrqdelta_rig STATIC core/rig/hamlib/hamlib.cpp)
  set_target_properties(qrqdelta_rig PROPERTIES POSITION_INDEPENDENT_CODE ON)
  target_link_libraries(qrqdelta_rig PUBLIC qrqdelta_core PRIVATE qrqdelta::hamlib)
  if(MSVC)
    # hamlib/rig.h includes <pthread.h> unconditionally and MSVC has none
    # (from SSTVAE). See the header for why a shim is safe here and what
    # keeps it so. SYSTEM, so it never shadows a real pthread.h elsewhere
    # and produces no warnings of its own.
    target_include_directories(qrqdelta_rig SYSTEM PRIVATE
      ${CMAKE_CURRENT_SOURCE_DIR}/third_party/msvc-pthread)
  endif()
endif()

# --- apps ----------------------------------------------------------------------
# qrqdelta_applog: the apps' log and quit signals (app/log.*, app/log_file.*). No Qt, so the
# core-only tools log as the host does.
add_library(qrqdelta_applog STATIC app/log.cpp app/log_file.cpp)
target_include_directories(qrqdelta_applog PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(qrqdelta_applog PUBLIC qrqdelta_core)

# The tools on the core alone (and qrqdelta_audio, if built): no station.
# qrq-delta-audio-check: the sound cards qrqdelta_audio sees, and a loopback test.
if(TARGET qrqdelta_audio)
  add_executable(qrq-delta-audio-check apps/qrqdelta_audio_check.cpp)
  target_link_libraries(qrq-delta-audio-check PRIVATE qrqdelta_audio)
endif()
# qrq-delta-monitor: receive only, every burst as a packet dump. A sound card
# with qrqdelta_audio; raw float32 input (--input-file) always.
add_executable(qrq-delta-monitor apps/qrqdelta_monitor.cpp)
target_link_libraries(qrq-delta-monitor PRIVATE qrqdelta_core)
if(TARGET qrqdelta_audio)
  target_link_libraries(qrq-delta-monitor PRIVATE qrqdelta_audio)
  target_compile_definitions(qrq-delta-monitor PRIVATE QRQDELTA_HAVE_AUDIO)
endif()
# qrq-delta-replay: a recording's receive audio through the engine, offline, for timing the receive path.
add_executable(qrq-delta-replay apps/qrqdelta_replay.cpp)
target_link_libraries(qrq-delta-replay PRIVATE qrqdelta_core qrqdelta_applog)

# qrq-delta-bench-turn: two engines in real time over AWGN, the receiving station's turnaround on the air.
add_executable(qrq-delta-bench-turn apps/qrqdelta_bench_turn.cpp)
target_link_libraries(qrq-delta-bench-turn PRIVATE qrqdelta_core)

# qrq-delta-bench-rx: a burst's decode latency by stage (receive, soft bits, prepare, decodes), offline.
add_executable(qrq-delta-bench-rx apps/qrqdelta_bench_rx.cpp)
target_link_libraries(qrq-delta-bench-rx PRIVATE qrqdelta_core)

# qrq-delta-bench-tx: time to build the longest accepted burst's audio, per mode, RV 0 and half RV 1.
add_executable(qrq-delta-bench-tx apps/qrqdelta_bench_tx.cpp)
target_link_libraries(qrq-delta-bench-tx PRIVATE qrqdelta_core)

# qrqdelta_station: the runtime both apps share (app/station.*, with its
# options, TCP servers and plot conversion beside it). Qt Core + Network,
# never Widgets.
if(NOT QRQDELTA_BUILD_HOST STREQUAL "OFF" OR NOT QRQDELTA_BUILD_GUI STREQUAL "OFF")
  find_package(Qt6 6.4 COMPONENTS Core Network QUIET)
  if(Qt6Network_FOUND)
    add_library(qrqdelta_station STATIC app/station.cpp app/transmitter.cpp app/options.cpp app/settings.cpp app/log_dir.cpp app/web_password.cpp app/tcp_servers.cpp app/rx_plot.cpp app/file_transfer.cpp app/files.cpp app/files_view.cpp
                                      app/language.cpp app/radio_setup.cpp
                                      app/realtime.cpp app/spectrum.cpp app/mode_ladder.cpp)
    target_include_directories(qrqdelta_station PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
    target_link_libraries(qrqdelta_station PUBLIC qrqdelta_core qrqdelta_applog Qt6::Core Qt6::Network)
    # one file per language (docs/translation.md): a new one only has to be there
    file(GLOB _languages CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/languages/*.json)
    qt_add_resources(qrqdelta_station languages PREFIX /languages BASE ${CMAKE_CURRENT_SOURCE_DIR}/languages FILES ${_languages})
    target_compile_definitions(qrqdelta_station PUBLIC QT_NO_KEYWORDS)  # the core has members named slots
    # RealtimeKit (real-time scheduling for the audio threads) is a D-Bus service: Linux, when Qt has DBus
    if(UNIX AND NOT APPLE AND NOT ANDROID)
      find_package(Qt6 6.4 COMPONENTS DBus QUIET)
      if(Qt6DBus_FOUND)
        target_link_libraries(qrqdelta_station PUBLIC Qt6::DBus)
        target_compile_definitions(qrqdelta_station PUBLIC QRQDELTA_HAVE_QTDBUS)
        message(STATUS "RealtimeKit (Qt DBus) for real-time audio threads")
      else()
        message(STATUS "Qt6 DBus not found: real-time audio threads only by direct permission, not RealtimeKit")
      endif()
    endif()
    # TCI (app/tci.*): the radio's audio, PTT and dial over a WebSocket, in place of a sound card and Hamlib
    find_package(Qt6 6.4 COMPONENTS WebSockets QUIET)
    if(Qt6WebSockets_FOUND)
      target_sources(qrqdelta_station PRIVATE app/tci.cpp)
      target_link_libraries(qrqdelta_station PUBLIC Qt6::WebSockets)
      target_compile_definitions(qrqdelta_station PUBLIC QRQDELTA_HAVE_TCI)
      message(STATUS "TCI (Qt WebSockets)")
    else()
      message(STATUS "Qt6 WebSockets not found: no --tci")
    endif()
    if(TARGET qrqdelta_audio)
      target_link_libraries(qrqdelta_station PUBLIC qrqdelta_audio)
      target_compile_definitions(qrqdelta_station PUBLIC QRQDELTA_HAVE_AUDIO)
    endif()
    if(TARGET qrqdelta_rig)
      target_link_libraries(qrqdelta_station PUBLIC qrqdelta_rig)
      target_compile_definitions(qrqdelta_station PUBLIC QRQDELTA_HAVE_RIG)
    endif()
  endif()
endif()

# Every executable linking libhamlib: findable at run time. Windows has no
# rpath, so the DLLs are copied beside it (test_gui in tests/ too: without
# them it died in the loader, which ctest showed as a silent 120 s hang).
function(qrqdelta_rig_rpath target)
  if(TARGET qrqdelta_rig AND QRQDELTA_HAMLIB_RUNTIME_DIR)
    set_property(TARGET ${target} APPEND PROPERTY BUILD_RPATH "${QRQDELTA_HAMLIB_RUNTIME_DIR}")
    if(COMMAND qrqdelta_hamlib_copy_runtime)  # not defined for a system Hamlib
      qrqdelta_hamlib_copy_runtime(${target})
    endif()
  endif()
endfunction()

if(NOT QRQDELTA_BUILD_HOST STREQUAL "OFF")
  if(TARGET qrqdelta_station)
    add_executable(qrq-delta-hf-host apps/qrqdelta_host.cpp)
    target_link_libraries(qrq-delta-hf-host PRIVATE qrqdelta_station)
    qrqdelta_rig_rpath(qrq-delta-hf-host)
  elseif(QRQDELTA_BUILD_HOST STREQUAL "ON")
    message(FATAL_ERROR "QRQDELTA_BUILD_HOST=ON but Qt6 Network was not found")
  else()
    message(STATUS "Qt6 Network not found; building without qrq-delta-hf-host")
  endif()
endif()

# qrq-delta-hf-web: the station headless, with the GUI's windows as a web page
# (web/): Qt Core, Network and WebSockets (the Monitor tab's live feed; TCI's
# too). Built with qrq-delta-hf-host.
if(NOT QRQDELTA_BUILD_HOST STREQUAL "OFF" AND TARGET qrqdelta_station AND NOT Qt6WebSockets_FOUND)
  message(STATUS "Qt6 WebSockets not found; building without qrq-delta-hf-web")
elseif(NOT QRQDELTA_BUILD_HOST STREQUAL "OFF" AND TARGET qrqdelta_station)
  add_library(qrqdelta_web STATIC web/web_ui.cpp)
  # qt_add_resources on the target: kept by the linker, though a static library's
  qt_add_resources(qrqdelta_web web_page PREFIX /web BASE web FILES web/index.html web/login.html web/setup.html)
  qt_add_resources(qrqdelta_web web_icon PREFIX /web BASE packaging FILES packaging/qrq-delta.svg)
  target_include_directories(qrqdelta_web PUBLIC web)
  target_link_libraries(qrqdelta_web PUBLIC qrqdelta_station Qt6::WebSockets)
  add_executable(qrq-delta-hf-web web/main.cpp)
  target_link_libraries(qrq-delta-hf-web PRIVATE qrqdelta_web)
  qrqdelta_rig_rpath(qrq-delta-hf-web)
endif()

# qrq-delta-hf-gui: a status window and a settings dialog over the same station.
# Qt Widgets only here (tools/check_layering.py); sound cards required.
if(NOT QRQDELTA_BUILD_GUI STREQUAL "OFF")
  set(_gui_missing "")
  find_package(Qt6 6.4 COMPONENTS Gui Widgets QUIET)
  if(NOT Qt6Widgets_FOUND)
    list(APPEND _gui_missing "Qt6 Widgets")
  endif()
  if(NOT TARGET qrqdelta_station)
    list(APPEND _gui_missing "Qt6 Network")
  endif()
  if(NOT TARGET qrqdelta_audio)
    list(APPEND _gui_missing "sound card audio (Qt6 Core for miniaudio, or Qt6 Multimedia with -DQRQDELTA_AUDIO_BACKEND=qt)")
  endif()
  string(REPLACE ";" ", " _gui_missing_text "${_gui_missing}")
  if(NOT _gui_missing)
    add_library(qrqdelta_gui STATIC gui/main_window.cpp gui/settings_dialog.cpp gui/waterfall.cpp gui/constellation.cpp
                gui/mode_ladder_view.cpp gui/theme.cpp gui/files_page.cpp gui/setup_wizard.cpp app/photo.cpp gui/theme/theme.qrc)
    set_target_properties(qrqdelta_gui PROPERTIES AUTOMOC ON AUTORCC ON)
    target_include_directories(qrqdelta_gui PUBLIC gui)
    target_link_libraries(qrqdelta_gui PUBLIC qrqdelta_station Qt6::Gui Qt6::Widgets)
    add_executable(qrq-delta-hf-gui gui/main.cpp packaging/icons.qrc)
    set_target_properties(qrq-delta-hf-gui PROPERTIES AUTORCC ON)
    target_link_libraries(qrq-delta-hf-gui PRIVATE qrqdelta_gui)
    qrqdelta_rig_rpath(qrq-delta-hf-gui)
    message(STATUS "qrq-delta-hf-gui: Qt ${Qt6_VERSION}")
  elseif(QRQDELTA_BUILD_GUI STREQUAL "ON")
    message(FATAL_ERROR "QRQDELTA_BUILD_GUI=ON but qrq-delta-hf-gui needs: ${_gui_missing_text}. "
                        "Install what is missing, or pass -DQRQDELTA_BUILD_GUI=OFF.")
  else()
    message(STATUS "Not building qrq-delta-hf-gui; missing: ${_gui_missing_text}")
  endif()
endif()

if(QRQDELTA_BUILD_TESTS)
  enable_testing()
  add_subdirectory(tests)
endif()

if(QRQDELTA_BUILD_PYMODULE)
  add_subdirectory(bindings)
endif()

# --- packaging: icon, version block, bundle (tools/package_app.sh) -------------
# Last, so it sees the apps however they were added. The GUI target is
# expected to be called qrq-delta-hf-gui.
set(QRQDELTA_PACKAGING_DIR "${CMAKE_CURRENT_SOURCE_DIR}/packaging")
# The FM profile's are QRQ-Delta's (qrq-delta-host, qrq-delta, qrq-delta-web), so one package can hold both profiles' (tools/package_app.sh).
if(QRQDELTA_PROFILE STREQUAL "hf")
  set(QRQDELTA_PRODUCT "QRQ-Delta HF")
  set(QRQDELTA_DESCRIPTION "QRQ-Delta HF data modem")
  set(QRQDELTA_BUNDLE_ID "io.github.korniza.qrqdelta.hf")
  set(QRQDELTA_ICON qrq-delta)
else()
  set(QRQDELTA_PRODUCT "QRQ-Delta")
  set(QRQDELTA_DESCRIPTION "QRQ-Delta VHF/UHF FM data modem")
  set(QRQDELTA_BUNDLE_ID "io.github.korniza.qrqdelta")
  set(QRQDELTA_ICON qrq-delta)
  set(QRQDELTA_NAME_qrq-delta-hf-host qrq-delta-host)
  set(QRQDELTA_NAME_qrq-delta-hf-gui qrq-delta)
  set(QRQDELTA_NAME_qrq-delta-hf-web qrq-delta-web)
  foreach(app qrq-delta-hf-host qrq-delta-hf-gui qrq-delta-hf-web)
    if(TARGET ${app})
      set_target_properties(${app} PROPERTIES OUTPUT_NAME ${QRQDELTA_NAME_${app}})
    endif()
  endforeach()
endif()
foreach(app qrq-delta-hf-host qrq-delta-hf-gui qrq-delta-hf-web qrq-delta-monitor)
  if(NOT TARGET ${app})
    continue()
  endif()
  if(WIN32)
    set(QRQDELTA_RC_NAME ${app})
    if(DEFINED QRQDELTA_NAME_${app})
      set(QRQDELTA_RC_NAME ${QRQDELTA_NAME_${app}})
    endif()
    configure_file(packaging/qrq-delta.rc.in ${CMAKE_BINARY_DIR}/${app}.rc @ONLY)
    target_sources(${app} PRIVATE ${CMAKE_BINARY_DIR}/${app}.rc)
  endif()
endforeach()
if(TARGET qrq-delta-hf-gui AND APPLE)
  target_sources(qrq-delta-hf-gui PRIVATE ${QRQDELTA_PACKAGING_DIR}/${QRQDELTA_ICON}.icns)
  set_source_files_properties(${QRQDELTA_PACKAGING_DIR}/${QRQDELTA_ICON}.icns PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
  set_target_properties(qrq-delta-hf-gui PROPERTIES
    MACOSX_BUNDLE ON
    MACOSX_BUNDLE_INFO_PLIST ${CMAKE_CURRENT_SOURCE_DIR}/cmake/MacOSXBundleInfo.plist.in
    MACOSX_BUNDLE_GUI_IDENTIFIER ${QRQDELTA_BUNDLE_ID}
    MACOSX_BUNDLE_BUNDLE_NAME "${QRQDELTA_PRODUCT}"
    MACOSX_BUNDLE_ICON_FILE ${QRQDELTA_ICON}.icns
    MACOSX_BUNDLE_SHORT_VERSION_STRING ${PROJECT_VERSION}
    MACOSX_BUNDLE_BUNDLE_VERSION ${PROJECT_VERSION})
endif()

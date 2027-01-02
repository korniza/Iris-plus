function(qrqdelta_test name)
  add_executable(test_${name} test_${name}.cpp)
  target_link_libraries(test_${name} PRIVATE qrqdelta_core)
  target_include_directories(test_${name} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
  add_test(NAME ${name} COMMAND test_${name})
endfunction()

file(GLOB QRQDELTA_TESTS CONFIGURE_DEPENDS test_*.cpp)
# Needs a device backend library; added below when it is built.
list(FILTER QRQDELTA_TESTS EXCLUDE REGEX "/test_(rig_hamlib|args|realtime|realtime_dbus|station_tx|rx_plot|mode_ladder|tci|log_file|file_transfer|first_setup)\\.cpp$")
if(WIN32)  # the rig bridge is POSIX only (core/rig/bridge.cpp)
  list(FILTER QRQDELTA_TESTS EXCLUDE REGEX "/test_rig_bridged?\\.cpp$")
endif()
foreach(src ${QRQDELTA_TESTS})
  get_filename_component(stem ${src} NAME_WE)
  string(REGEX REPLACE "^test_" "" name ${stem})
  qrqdelta_test(${name})
endforeach()

# Threads that must never hang: a wedge is a Timeout, not a stuck run.
set_tests_properties(audio rig PROPERTIES TIMEOUT 120)
if(NOT WIN32)
  set_tests_properties(rig_bridge rig_bridged PROPERTIES TIMEOUT 180)
endif()

# The libhamlib backend against Hamlib's dummy rig, directly and through a
# rigctld (model 2, the host's default path).
if(TARGET qrqdelta_rig AND NOT WIN32)
  qrqdelta_test(rig_hamlib)
  target_link_libraries(test_rig_hamlib PRIVATE qrqdelta_rig)
  find_program(QRQDELTA_RIGCTLD rigctld HINTS "${QRQDELTA_HAMLIB_ROOT}/bin" NO_CACHE)
  target_compile_definitions(test_rig_hamlib PRIVATE "QRQDELTA_RIGCTLD=\"${QRQDELTA_RIGCTLD}\"")
  if(QRQDELTA_HAMLIB_RUNTIME_DIR)
    set_property(TARGET test_rig_hamlib APPEND PROPERTY BUILD_RPATH "${QRQDELTA_HAMLIB_RUNTIME_DIR}")
  endif()
  set_tests_properties(rig_hamlib PROPERTIES TIMEOUT 120)
endif()

# The log files (app/log_file.*).
qrqdelta_test(log_file)
target_link_libraries(test_log_file PRIVATE qrqdelta_applog)

# qrq-delta-hf-host's rig options (app/options.*).
if(TARGET qrqdelta_station)
  qrqdelta_test(args)
  target_link_libraries(test_args PRIVATE qrqdelta_station)
  qrqdelta_rig_rpath(test_args)
  # real-time scheduling for the audio threads (app/realtime.*)
  qrqdelta_test(realtime)
  target_link_libraries(test_realtime PRIVATE qrqdelta_station)
  # the same, refused on several threads at once, against a fake RealtimeKit on a private bus
  if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND TARGET Qt6::DBus)
    qrqdelta_test(realtime_dbus)
    target_link_libraries(test_realtime_dbus PRIVATE qrqdelta_station)
    set_tests_properties(realtime_dbus PROPERTIES TIMEOUT 120 SKIP_RETURN_CODE 77)
  endif()
  # a burst as constellation-plot points (app/rx_plot.*)
  qrqdelta_test(rx_plot)
  target_link_libraries(test_rx_plot PRIVATE qrqdelta_station)
  # the main screens' mode ladder (app/mode_ladder.*)
  qrqdelta_test(mode_ladder)
  target_link_libraries(test_mode_ladder PRIVATE qrqdelta_station)
  # a file from one station to another (app/file_transfer.*, app/files.*), at last over two real modems
  qrqdelta_test(file_transfer)
  target_link_libraries(test_file_transfer PRIVATE qrqdelta_station)
  qrqdelta_rig_rpath(test_file_transfer)
  set_tests_properties(file_transfer PROPERTIES TIMEOUT 400 RESOURCE_LOCK station_ports)
  # the languages, and the radio's settings from what is plugged in (app/language.*, app/radio_setup.*)
  qrqdelta_test(first_setup)
  target_link_libraries(test_first_setup PRIVATE qrqdelta_station)
  qrqdelta_rig_rpath(test_first_setup)
  # the transmit thread: no hole in a burst while the receive loop is stalled, and ABORT (over pipe audio)
  qrqdelta_test(station_tx)
  target_link_libraries(test_station_tx PRIVATE qrqdelta_station)
  qrqdelta_rig_rpath(test_station_tx)
  # free_port_triple: station_tx, tci and gui each find three free ports, release them, and have a Station open them
  # again. Run together they can take each other's, and then Station::start throws.
  set_tests_properties(station_tx PROPERTIES TIMEOUT 300 RESOURCE_LOCK station_ports)
  # the station over TCI against a fake server (app/tci.*)
  if(TARGET Qt6::WebSockets)
    qrqdelta_test(tci)
    target_link_libraries(test_tci PRIVATE qrqdelta_station)
    qrqdelta_rig_rpath(test_tci)
    set_tests_properties(tci PROPERTIES TIMEOUT 240 RESOURCE_LOCK station_ports)
  endif()
endif()

# qrq-delta-hf-gui's window, offscreen, over pipe audio (no device, no display).
# Its source is gui/test_gui.cpp: Qt Widgets stay under gui/ (tools/check_layering.py).
if(TARGET qrqdelta_gui)
  add_executable(test_gui ${PROJECT_SOURCE_DIR}/gui/test_gui.cpp)
  target_link_libraries(test_gui PRIVATE qrqdelta_gui)
  target_include_directories(test_gui PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
  target_compile_definitions(test_gui PRIVATE "QRQDELTA_GUI_SHOT=\"${PROJECT_BINARY_DIR}/qrqdelta_gui_shot.png\"")
  qrqdelta_rig_rpath(test_gui)
  add_test(NAME gui COMMAND test_gui)
  set_tests_properties(gui PROPERTIES TIMEOUT 120 RESOURCE_LOCK station_ports ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

  # The Files page and the setup wizard, in two languages
  add_executable(test_files_page ${PROJECT_SOURCE_DIR}/gui/test_files_page.cpp ${PROJECT_SOURCE_DIR}/packaging/icons.qrc)
  target_link_libraries(test_files_page PRIVATE qrqdelta_gui)
  target_include_directories(test_files_page PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
  qrqdelta_rig_rpath(test_files_page)
  add_test(NAME files_page COMMAND test_files_page)
  set_tests_properties(files_page PROPERTIES TIMEOUT 120 RESOURCE_LOCK station_ports ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endif()

# The Android app's screens, on a desktop that has Qt Quick
if(QRQDELTA_PROFILE STREQUAL "fm" AND TARGET qrqdelta_station)
  find_package(Qt6 QUIET COMPONENTS Gui Quick QuickControls2)
  if(Qt6Quick_FOUND AND Qt6QuickControls2_FOUND)
    add_subdirectory(${PROJECT_SOURCE_DIR}/android-app/tests android-app)
  endif()
endif()

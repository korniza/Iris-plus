# The pybind11 module that lets pytest drive the C++ core. It must be built
# for the interpreter that runs pytest (tools/build_native.sh passes the
# venv's), and lands in build/python, which tests/native_subs puts on
# sys.path: a test fixture, never installed, so a stale copy can't shadow it.
find_package(Python3 COMPONENTS Interpreter Development.Module REQUIRED)
set(PYBIND11_FINDPYTHON ON)
find_package(pybind11 CONFIG REQUIRED)

file(GLOB QRQDELTA_BIND_SOURCES CONFIGURE_DEPENDS *.cpp)
pybind11_add_module(qrqdelta_native MODULE ${QRQDELTA_BIND_SOURCES})
target_link_libraries(qrqdelta_native PRIVATE qrqdelta_core)
set_target_properties(qrqdelta_native PROPERTIES LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/python)
message(STATUS "pybind11 module will be built for ${Python3_EXECUTABLE}")

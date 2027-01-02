// qrqdelta_native: the C++ core as Python functions, for `pytest --native`'s
// substitutions (tests/native_subs/) and the tests/test_native_*.py parity
// tests. Never installed: tests/native_subs/__init__.py puts build/python on
// sys.path.
// One bind_<module>.cpp per Python module it stands in for (native/README.md
// maps them); register it here.

#include "convert.hpp"
#include "util/pool.hpp"

#include <string>

#include "config/config.hpp"

namespace qrqdelta::bind {
void bind_codes(py::module_&);
void bind_config(py::module_&);
void bind_constellation(py::module_&);
void bind_cpm(py::module_&);
void bind_polar(py::module_&);
void bind_equalizer(py::module_&);
void bind_dsp(py::module_&);
void bind_cwid(py::module_&);
void bind_waveform(py::module_&);
void bind_ldpc(py::module_&);
void bind_timing(py::module_&);
void bind_arq(py::module_&);
void bind_arq_link(py::module_&);
void bind_audio(py::module_&);
void bind_modem(py::module_&);
void bind_tnc(py::module_&);
void bind_receiver(py::module_&);
void bind_arq_phy(py::module_&);
void bind_kisslink(py::module_&);
void bind_engine(py::module_&);
void bind_host(py::module_&);
void bind_hand(py::module_&);
void bind_neural(py::module_&);
void bind_sounding(py::module_&);
void bind_front(py::module_&);
void bind_singlecarrier(py::module_&);
}

PYBIND11_MODULE(qrqdelta_native, m) {
    // Bumped when the module's Python-facing signatures change, so
    // tests/native_subs (its ABI) refuses a stale build instead of failing
    // confusingly.
    m.attr("__abi__") = 22;
    // The radio service it was built for (cmake -DQRQDELTA_PROFILE): tests/native_subs
    // refuses a build of another profile than QRQDELTA_PROFILE.
    m.attr("__profile__") = std::string(qrqdelta::config::PROFILE);
    qrqdelta::bind::bind_codes(m);
    qrqdelta::bind::bind_config(m);
    qrqdelta::bind::bind_constellation(m);
    qrqdelta::bind::bind_cpm(m);
    qrqdelta::bind::bind_polar(m);
    qrqdelta::bind::bind_equalizer(m);
    qrqdelta::bind::bind_dsp(m);
    qrqdelta::bind::bind_cwid(m);
    qrqdelta::bind::bind_waveform(m);
    qrqdelta::bind::bind_ldpc(m);
    qrqdelta::bind::bind_timing(m);
    qrqdelta::bind::bind_arq(m);
    qrqdelta::bind::bind_arq_link(m);
    qrqdelta::bind::bind_audio(m);
    qrqdelta::bind::bind_modem(m);
    qrqdelta::bind::bind_tnc(m);
    qrqdelta::bind::bind_receiver(m);
    qrqdelta::bind::bind_arq_phy(m);
    qrqdelta::bind::bind_kisslink(m);
    qrqdelta::bind::bind_engine(m);
    qrqdelta::bind::bind_host(m);
    qrqdelta::bind::bind_hand(m);
    qrqdelta::bind::bind_neural(m);
    qrqdelta::bind::bind_sounding(m);
    qrqdelta::bind::bind_front(m);
    qrqdelta::bind::bind_singlecarrier(m);
    m.def("set_threads", &qrqdelta::pool::set_threads, pybind11::arg("n"), "Shared pool size, caller included; < 1: default.");
    m.def("threads", &qrqdelta::pool::threads);
}

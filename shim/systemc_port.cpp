// systemc-sys: 端口（sc_in/sc_out/sc_inout）的 C 接口实现。

#include "systemc_shim_internal.h"

#include <systemc>

#include <cstdio>

using namespace sysc_shim;

extern "C" {

#define SYSC_PORT_IMPL(SUFFIX, TYPE)                                           \
  sysc_port* sysc_port_##SUFFIX##_new(const char* name, sysc_port_dir dir) {   \
    try {                                                                      \
      return new sysc_port_impl<TYPE>(                                        \
          sc_core::sc_module_name(sc_core::sc_gen_unique_name(name)), dir);   \
    } catch (const sc_core::sc_report& report) {                               \
      std::fprintf(stderr, "SystemC port error: %s\n", report.what());         \
      std::abort();                                                            \
    }                                                                          \
  }                                                                            \
  TYPE sysc_port_##SUFFIX##_read(const sysc_port* port) {                      \
    return static_cast<const sysc_port_impl<TYPE>*>(port)->read();             \
  }                                                                            \
  void sysc_port_##SUFFIX##_write(sysc_port* port, TYPE value) {               \
    static_cast<sysc_port_impl<TYPE>*>(port)->write(value);                    \
  }                                                                            \
  void sysc_port_##SUFFIX##_bind(sysc_port* port, sysc_signal* signal) {       \
    static_cast<sysc_port_impl<TYPE>*>(port)->bind(signal);                    \
  }

SYSC_PORT_IMPL(int32, int32_t)
SYSC_PORT_IMPL(uint32, uint32_t)
SYSC_PORT_IMPL(int64, int64_t)
SYSC_PORT_IMPL(uint64, uint64_t)
SYSC_PORT_IMPL(float, float)
SYSC_PORT_IMPL(double, double)
#undef SYSC_PORT_IMPL

sysc_port* sysc_port_bool_new(const char* name, sysc_port_dir dir) {
  return new sysc_port_impl<bool>(
      sc_core::sc_module_name(sc_core::sc_gen_unique_name(name)), dir);
}

int sysc_port_bool_read(const sysc_port* port) {
  return static_cast<const sysc_port_impl<bool>*>(port)->read() ? 1 : 0;
}

void sysc_port_bool_write(sysc_port* port, int value) {
  static_cast<sysc_port_impl<bool>*>(port)->write(value != 0);
}

void sysc_port_bool_bind(sysc_port* port, sysc_signal* signal) {
  static_cast<sysc_port_impl<bool>*>(port)->bind(signal);
}

const sysc_event* sysc_port_default_event(const sysc_port* port) {
  return &port->default_event();
}

}  // extern "C"

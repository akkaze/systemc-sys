// systemc-sys: TLM-1 analysis 端口与订阅者的 C 接口实现。

#include "systemc_shim_internal.h"

#include <systemc>
#include <tlm>

using namespace sysc_shim;

struct sysc_analysis_port : sc_core::sc_module {
  explicit sysc_analysis_port(sc_core::sc_module_name name)
      : sc_core::sc_module(name) {}
};

struct sysc_analysis_subscriber {
  virtual ~sysc_analysis_subscriber() = default;
};

template <typename T>
struct sysc_analysis_port_impl : sysc_analysis_port {
  tlm::tlm_analysis_port<T> port;
  explicit sysc_analysis_port_impl(sc_core::sc_module_name name)
      : sysc_analysis_port(name), port("analysis") {}
};

template <typename T>
struct sysc_analysis_subscriber_impl : sysc_analysis_subscriber,
                                       tlm::tlm_analysis_if<T> {
  using Fn = void (*)(void*, T);
  Fn fn;
  void* user;

  sysc_analysis_subscriber_impl(Fn fn, void* user) : fn(fn), user(user) {}
  void write(const T& value) override { fn(user, value); }
};

struct sysc_analysis_subscriber_bool : sysc_analysis_subscriber,
                                       tlm::tlm_analysis_if<bool> {
  sysc_analysis_bool_fn fn;
  void* user;

  sysc_analysis_subscriber_bool(sysc_analysis_bool_fn fn, void* user)
      : fn(fn), user(user) {}
  void write(const bool& value) override { fn(user, value ? 1 : 0); }
};

extern "C" {

#define SYSC_ANALYSIS_IMPL(SUFFIX, TYPE)                                       \
  sysc_analysis_port* sysc_analysis_##SUFFIX##_port_new(const char* name) {    \
    return new sysc_analysis_port_impl<TYPE>(                                 \
        sc_core::sc_module_name(sc_core::sc_gen_unique_name(name)));          \
  }                                                                            \
  void sysc_analysis_##SUFFIX##_port_write(sysc_analysis_port* port,           \
                                           TYPE value) {                       \
    static_cast<sysc_analysis_port_impl<TYPE>*>(port)->port.write(value);      \
  }                                                                            \
  sysc_analysis_subscriber* sysc_analysis_##SUFFIX##_subscriber_new(           \
      sysc_analysis_##SUFFIX##_fn fn, void* user) {                            \
    return new sysc_analysis_subscriber_impl<TYPE>(fn, user);                  \
  }                                                                            \
  void sysc_analysis_##SUFFIX##_bind(sysc_analysis_port* port,                 \
                                     sysc_analysis_subscriber* subscriber) {   \
    auto* typed_port = static_cast<sysc_analysis_port_impl<TYPE>*>(port);      \
    auto* typed_subscriber =                                                   \
        static_cast<sysc_analysis_subscriber_impl<TYPE>*>(subscriber);         \
    typed_port->port.bind(*typed_subscriber);                                  \
  }

SYSC_ANALYSIS_IMPL(int32, int32_t)
SYSC_ANALYSIS_IMPL(uint32, uint32_t)
SYSC_ANALYSIS_IMPL(int64, int64_t)
SYSC_ANALYSIS_IMPL(uint64, uint64_t)
SYSC_ANALYSIS_IMPL(float, float)
SYSC_ANALYSIS_IMPL(double, double)
#undef SYSC_ANALYSIS_IMPL

sysc_analysis_port* sysc_analysis_bool_port_new(const char* name) {
  return new sysc_analysis_port_impl<bool>(
      sc_core::sc_module_name(sc_core::sc_gen_unique_name(name)));
}

void sysc_analysis_bool_port_write(sysc_analysis_port* port, int value) {
  static_cast<sysc_analysis_port_impl<bool>*>(port)->port.write(value != 0);
}

sysc_analysis_subscriber* sysc_analysis_bool_subscriber_new(
    sysc_analysis_bool_fn fn, void* user) {
  return new sysc_analysis_subscriber_bool(fn, user);
}

void sysc_analysis_bool_bind(sysc_analysis_port* port,
                             sysc_analysis_subscriber* subscriber) {
  auto* typed_port = static_cast<sysc_analysis_port_impl<bool>*>(port);
  auto* typed_subscriber =
      static_cast<sysc_analysis_subscriber_bool*>(subscriber);
  typed_port->port.bind(*typed_subscriber);
}

}  // extern "C"

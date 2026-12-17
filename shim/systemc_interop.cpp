// systemc-sys: 与已有 C++ SystemC 模型按层次名互操作的 C 接口实现。
//
// 所有绑定都通过 sc_find_object + dynamic_cast 完成：Rust 侧只需给出
// 层次路径（如 "top.port"），找不到对象或类型不匹配时返回 sysc_bind_status。

#include "systemc_shim_internal.h"

#include <systemc>
#include <tlm>

using namespace sysc_shim;

namespace {

// 把 Rust 信号挂到 C++ 模块的端口上。
template <typename T>
sysc_bind_status bind_signal_to_external_port(sc_core::sc_signal<T>& sig,
                                              const char* path) {
  sc_core::sc_object* obj = sc_core::sc_find_object(path);
  if (obj == nullptr) {
    return SYSC_BIND_NOT_FOUND;
  }
  if (auto* in = dynamic_cast<sc_core::sc_in<T>*>(obj)) {
    in->bind(static_cast<sc_core::sc_signal_in_if<T>&>(sig));
    return SYSC_BIND_OK;
  }
  if (auto* out = dynamic_cast<sc_core::sc_out<T>*>(obj)) {
    out->bind(static_cast<sc_core::sc_signal_inout_if<T>&>(sig));
    return SYSC_BIND_OK;
  }
  if (auto* inout = dynamic_cast<sc_core::sc_inout<T>*>(obj)) {
    inout->bind(static_cast<sc_core::sc_signal_inout_if<T>&>(sig));
    return SYSC_BIND_OK;
  }
  return SYSC_BIND_WRONG_KIND;
}

// 把 Rust 端口挂到 C++ 模块的信号上。
template <typename T>
sysc_bind_status bind_port_to_external_signal(sysc_port_impl<T>& port,
                                              const char* path) {
  sc_core::sc_object* obj = sc_core::sc_find_object(path);
  if (obj == nullptr) {
    return SYSC_BIND_NOT_FOUND;
  }
  auto* sig = dynamic_cast<sc_core::sc_signal<T>*>(obj);
  if (sig == nullptr) {
    return SYSC_BIND_WRONG_KIND;
  }
  if (port.in != nullptr) {
    port.in->bind(static_cast<sc_core::sc_signal_in_if<T>&>(*sig));
  } else if (port.out != nullptr) {
    port.out->bind(static_cast<sc_core::sc_signal_inout_if<T>&>(*sig));
  } else {
    port.inout->bind(static_cast<sc_core::sc_signal_inout_if<T>&>(*sig));
  }
  return SYSC_BIND_OK;
}

}  // namespace

extern "C" {

sysc_bind_status sysc_tlm_initiator_bind_external(sysc_tlm_initiator* initiator,
                                                   const char* path) {
  sc_core::sc_object* obj = sc_core::sc_find_object(path);
  if (obj == nullptr) {
    return SYSC_BIND_NOT_FOUND;
  }
  if (auto* socket = dynamic_cast<tlm::tlm_target_socket<>*>(obj)) {
    initiator->socket.bind(*socket);
    return SYSC_BIND_OK;
  }
  return SYSC_BIND_WRONG_KIND;
}

sysc_bind_status sysc_tlm_target_bind_external(sysc_tlm_target* target,
                                               const char* path) {
  sc_core::sc_object* obj = sc_core::sc_find_object(path);
  if (obj == nullptr) {
    return SYSC_BIND_NOT_FOUND;
  }
  if (auto* socket = dynamic_cast<tlm::tlm_initiator_socket<>*>(obj)) {
    socket->bind(target->socket);
    return SYSC_BIND_OK;
  }
  return SYSC_BIND_WRONG_KIND;
}

#define SYSC_EXTERNAL_BIND_IMPL(SUFFIX, TYPE)                                 \
  sysc_bind_status sysc_signal_##SUFFIX##_bind_external_port(                 \
      sysc_signal* signal, const char* path) {                                \
    return bind_signal_to_external_port<TYPE>(as_typed<TYPE>(signal)->sig,    \
                                              path);                          \
  }                                                                           \
  sysc_bind_status sysc_port_##SUFFIX##_bind_external_signal(                 \
      sysc_port* port, const char* path) {                                    \
    return bind_port_to_external_signal<TYPE>(                                \
        *static_cast<sysc_port_impl<TYPE>*>(port), path);                     \
  }

SYSC_EXTERNAL_BIND_IMPL(int32, int32_t)
SYSC_EXTERNAL_BIND_IMPL(uint32, uint32_t)
SYSC_EXTERNAL_BIND_IMPL(int64, int64_t)
SYSC_EXTERNAL_BIND_IMPL(uint64, uint64_t)
SYSC_EXTERNAL_BIND_IMPL(float, float)
SYSC_EXTERNAL_BIND_IMPL(double, double)
#undef SYSC_EXTERNAL_BIND_IMPL

sysc_bind_status sysc_signal_bool_bind_external_port(sysc_signal* signal,
                                                     const char* path) {
  return bind_signal_to_external_port<bool>(as_bool(signal)->sig, path);
}

sysc_bind_status sysc_port_bool_bind_external_signal(sysc_port* port,
                                                     const char* path) {
  return bind_port_to_external_signal<bool>(
      *static_cast<sysc_port_impl<bool>*>(port), path);
}

sysc_bind_status sysc_clock_bind_external_port(sysc_clock* clock,
                                               const char* path) {
  sc_core::sc_object* obj = sc_core::sc_find_object(path);
  if (obj == nullptr) {
    return SYSC_BIND_NOT_FOUND;
  }
  if (auto* in = dynamic_cast<sc_core::sc_in<bool>*>(obj)) {
    in->bind(static_cast<sc_core::sc_signal_in_if<bool>&>(clock->clk));
    return SYSC_BIND_OK;
  }
  return SYSC_BIND_WRONG_KIND;
}

}  // extern "C"

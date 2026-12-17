/*
 * systemc-sys: C++ 门面层的内部共享声明。
 *
 * 这里只放会被多个 .cpp 复用的内容：
 * - 时间单位换算与字符串拷贝等 inline 辅助函数；
 * - 类型擦除的信号基类、模板实现与向下转型函数（signal/port/interop 共享）；
 * - 时钟与追踪文件的句柄结构；
 * - 端口模板（port/interop 共享）；
 * - TLM 目标端/发起端的结构定义（方法实现放在 systemc_tlm.cpp）。
 *
 * 对外 ABI 仍然只由 systemc_shim.h 描述，本头文件不对外发布。
 */
#ifndef SYSTEMC_SYS_SHIM_INTERNAL_H
#define SYSTEMC_SYS_SHIM_INTERNAL_H

#include "systemc_shim.h"

#include <systemc>
#include <tlm>

#include <cstdlib>
#include <cstring>
#include <string>

namespace sysc_shim {

inline sc_core::sc_time_unit to_unit(sysc_time_unit unit) {
  switch (unit) {
    case SYSC_FS:
      return sc_core::SC_FS;
    case SYSC_PS:
      return sc_core::SC_PS;
    case SYSC_NS:
      return sc_core::SC_NS;
    case SYSC_US:
      return sc_core::SC_US;
    case SYSC_MS:
      return sc_core::SC_MS;
    case SYSC_SEC:
      return sc_core::SC_SEC;
  }
  return sc_core::SC_NS;
}

inline sc_core::sc_time to_time(double value, sysc_time_unit unit) {
  return sc_core::sc_time(value, to_unit(unit));
}

inline double unit_seconds(sysc_time_unit unit) {
  switch (unit) {
    case SYSC_FS:
      return 1e-15;
    case SYSC_PS:
      return 1e-12;
    case SYSC_NS:
      return 1e-9;
    case SYSC_US:
      return 1e-6;
    case SYSC_MS:
      return 1e-3;
    case SYSC_SEC:
      return 1.0;
  }
  return 1e-9;
}

// 把 std::string 复制成由 malloc 分配的 C 字符串，交给 sysc_string_free 释放。
inline char* duplicate_string(const std::string& value) {
  char* result = static_cast<char*>(std::malloc(value.size() + 1));
  if (result == nullptr) {
    return nullptr;
  }
  std::memcpy(result, value.c_str(), value.size() + 1);
  return result;
}

}  // namespace sysc_shim

// ---------------------------------------------------------------------------
// 信号：类型擦除基类与模板实现
// ---------------------------------------------------------------------------

struct sysc_signal {
  virtual ~sysc_signal() = default;
  virtual const sc_core::sc_event& value_changed_event() const = 0;
  virtual const sc_core::sc_event* posedge_event() const { return nullptr; }
  virtual const sc_core::sc_event* negedge_event() const { return nullptr; }
  virtual void trace(sc_core::sc_trace_file* file, const char* name) const = 0;
};

template <typename T>
struct sysc_signal_impl : sysc_signal {
  sc_core::sc_signal<T> sig;

  sysc_signal_impl(const char* name, const T& initial) : sig(name, initial) {}

  const sc_core::sc_event& value_changed_event() const override {
    return sig.value_changed_event();
  }

  void trace(sc_core::sc_trace_file* file, const char* name) const override {
    sc_core::sc_trace(file, sig, std::string(name));
  }
};

struct sysc_signal_bool : sysc_signal {
  sc_core::sc_signal<bool> sig;

  sysc_signal_bool(const char* name, bool initial) : sig(name, initial) {}

  const sc_core::sc_event& value_changed_event() const override {
    return sig.value_changed_event();
  }

  const sc_core::sc_event* posedge_event() const override {
    return &sig.posedge_event();
  }

  const sc_core::sc_event* negedge_event() const override {
    return &sig.negedge_event();
  }

  void trace(sc_core::sc_trace_file* file, const char* name) const override {
    sc_core::sc_trace(file, sig, std::string(name));
  }
};

namespace sysc_shim {

template <typename T>
sysc_signal_impl<T>* as_typed(sysc_signal* signal) {
  return static_cast<sysc_signal_impl<T>*>(signal);
}

template <typename T>
const sysc_signal_impl<T>* as_typed(const sysc_signal* signal) {
  return static_cast<const sysc_signal_impl<T>*>(signal);
}

inline sysc_signal_bool* as_bool(sysc_signal* signal) {
  return static_cast<sysc_signal_bool*>(signal);
}

inline const sysc_signal_bool* as_bool(const sysc_signal* signal) {
  return static_cast<const sysc_signal_bool*>(signal);
}

}  // namespace sysc_shim

// ---------------------------------------------------------------------------
// 时钟与追踪文件
// ---------------------------------------------------------------------------

struct sysc_clock {
  sc_core::sc_clock clk;

  sysc_clock(const char* name, const sc_core::sc_time& period,
             double duty_cycle, const sc_core::sc_time& start,
             bool posedge_first)
      : clk(name, period, duty_cycle, start, posedge_first) {}
};

struct sysc_trace_file {
  sc_core::sc_trace_file* file;
};

// ---------------------------------------------------------------------------
// 端口
// ---------------------------------------------------------------------------

struct sysc_port : sc_core::sc_module {
  explicit sysc_port(sc_core::sc_module_name name) : sc_core::sc_module(name) {}
  virtual const sc_core::sc_event& default_event() const = 0;
};

template <typename T>
struct sysc_port_impl : sysc_port {
  sc_core::sc_in<T>* in = nullptr;
  sc_core::sc_out<T>* out = nullptr;
  sc_core::sc_inout<T>* inout = nullptr;

  // sc_module_name 作为派生类构造参数，生命周期覆盖端口创建，
  // 这样 SystemC 才能识别端口所属的模块。
  sysc_port_impl(sc_core::sc_module_name name, sysc_port_dir dir)
      : sysc_port(name) {
    switch (dir) {
      case SYSC_PORT_IN:
        in = new sc_core::sc_in<T>("port");
        break;
      case SYSC_PORT_OUT:
        out = new sc_core::sc_out<T>("port");
        break;
      default:
        inout = new sc_core::sc_inout<T>("port");
        break;
    }
  }

  const sc_core::sc_event& default_event() const override {
    if (in != nullptr) return (*in)->default_event();
    if (out != nullptr) return (*out)->default_event();
    return (*inout)->default_event();
  }

  T read() const {
    if (in != nullptr) return (*in)->read();
    if (out != nullptr) return (*out)->read();
    return (*inout)->read();
  }

  void write(const T& value) {
    if (out != nullptr) {
      (*out)->write(value);
    } else if (inout != nullptr) {
      (*inout)->write(value);
    }
  }

  void bind(sysc_signal* signal) {
    auto& sig = sysc_shim::as_typed<T>(signal)->sig;
    if (in != nullptr) {
      in->bind(sig);
    } else if (out != nullptr) {
      out->bind(sig);
    } else {
      inout->bind(sig);
    }
  }
};

// ---------------------------------------------------------------------------
// TLM-2.0：目标端与发起端（方法实现在 systemc_tlm.cpp）
// ---------------------------------------------------------------------------

struct sysc_tlm_target : sc_core::sc_module, tlm::tlm_fw_transport_if<> {
  tlm::tlm_target_socket<32> socket;

  sysc_tlm_b_transport_fn b_transport_fn = nullptr;
  void* b_transport_user = nullptr;
  sysc_tlm_nb_transport_fn nb_fw_fn = nullptr;
  void* nb_fw_user = nullptr;
  sysc_tlm_get_dmi_fn dmi_fn = nullptr;
  void* dmi_user = nullptr;
  sysc_tlm_transport_dbg_fn dbg_fn = nullptr;
  void* dbg_user = nullptr;

  explicit sysc_tlm_target(sc_core::sc_module_name name);

  void b_transport(tlm::tlm_generic_payload& txn,
                   sc_core::sc_time& delay) override;
  tlm::tlm_sync_enum nb_transport_fw(tlm::tlm_generic_payload& txn,
                                     tlm::tlm_phase& phase,
                                     sc_core::sc_time& delay) override;
  bool get_direct_mem_ptr(tlm::tlm_generic_payload& txn,
                          tlm::tlm_dmi& dmi_data) override;
  unsigned int transport_dbg(tlm::tlm_generic_payload& txn) override;
};

struct sysc_tlm_initiator : sc_core::sc_module, tlm::tlm_bw_transport_if<> {
  tlm::tlm_initiator_socket<32> socket;

  sysc_tlm_nb_transport_fn nb_bw_fn = nullptr;
  void* nb_bw_user = nullptr;
  sysc_tlm_invalidate_dmi_fn invalidate_fn = nullptr;
  void* invalidate_user = nullptr;

  explicit sysc_tlm_initiator(sc_core::sc_module_name name);

  tlm::tlm_sync_enum nb_transport_bw(tlm::tlm_generic_payload& txn,
                                     tlm::tlm_phase& phase,
                                     sc_core::sc_time& delay) override;
  void invalidate_direct_mem_ptr(sc_dt::uint64 start,
                                 sc_dt::uint64 end) override;
};

#endif  // SYSTEMC_SYS_SHIM_INTERNAL_H

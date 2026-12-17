// systemc-sys: SystemC C++ 门面层实现。
//
// 设计要点：
// 1. 所有 C++ 对象都用 new 在堆上分配，生命周期与仿真进程一致；
//    Rust 侧不负责析构（SystemC 的模型库本身也不强调动态销毁）。
// 2. 每个 Rust 回调（method/thread）都由一个独立的 sc_module 子模块承载，
//    这样可以在运行期动态注册任意数量的进程，而不需要固定数量的槽位。
// 3. 信号通过类型擦除基类 sysc_signal 暴露，具体类型在内部用模板实现。

#include "systemc_shim.h"

#include <systemc>
#include <tlm>
#include <tlm_utils/tlm_quantumkeeper.h>
#include <sysc/kernel/sc_spawn.h>

#include <cstdlib>
#include <cstring>
#include <cstdio>
#include <string>

// SystemC 自带的 main() 会调用 sc_main，共享版库在链接期要求该符号存在。
// Rust 程序以 Rust 的 main 为入口，这里提供一个不会被调用的占位实现。
extern "C" int sc_main(int, char**) { return 0; }

namespace {

sc_core::sc_time_unit to_unit(sysc_time_unit unit) {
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

sc_core::sc_time to_time(double value, sysc_time_unit unit) {
  return sc_core::sc_time(value, to_unit(unit));
}

double unit_seconds(sysc_time_unit unit) {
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

char* duplicate_string(const std::string& value) {
  char* result = static_cast<char*>(std::malloc(value.size() + 1));
  if (result == nullptr) {
    return nullptr;
  }
  std::memcpy(result, value.c_str(), value.size() + 1);
  return result;
}

}  // namespace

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

namespace {

template <typename T>
sysc_signal_impl<T>* as_typed(sysc_signal* signal) {
  return static_cast<sysc_signal_impl<T>*>(signal);
}

template <typename T>
const sysc_signal_impl<T>* as_typed(const sysc_signal* signal) {
  return static_cast<const sysc_signal_impl<T>*>(signal);
}

sysc_signal_bool* as_bool(sysc_signal* signal) {
  return static_cast<sysc_signal_bool*>(signal);
}

const sysc_signal_bool* as_bool(const sysc_signal* signal) {
  return static_cast<const sysc_signal_bool*>(signal);
}

}  // namespace

// ---------------------------------------------------------------------------
// 模块与进程
// ---------------------------------------------------------------------------

struct sysc_module : sc_core::sc_module {
  explicit sysc_module(sc_core::sc_module_name name) : sc_core::sc_module(name) {}
};

namespace {

// 单个方法进程的载体：一个子模块对应一个 Rust 回调。
struct sysc_method_host : sc_core::sc_module {
  SC_HAS_PROCESS(sysc_method_host);

  sysc_method_host(sc_core::sc_module_name name, sysc_fn fn, void* user,
                   const sysc_event* const* events, size_t event_count,
                   bool dont_initialize_process)
      : sc_core::sc_module(name), fn_(fn), user_(user) {
    SC_METHOD(body);
    for (size_t i = 0; i < event_count; ++i) {
      sensitive << *events[i];
    }
    if (dont_initialize_process) {
      dont_initialize();
    }
  }

  void body() { fn_(user_); }

  sysc_fn fn_;
  void* user_;
};

struct sysc_thread_host : sc_core::sc_module {
  SC_HAS_PROCESS(sysc_thread_host);

  sysc_thread_host(sc_core::sc_module_name name, sysc_fn fn, void* user,
                   const sysc_event* const* events, size_t event_count)
      : sc_core::sc_module(name), fn_(fn), user_(user) {
    SC_THREAD(body);
    for (size_t i = 0; i < event_count; ++i) {
      sensitive << *events[i];
    }
  }

  void body() { fn_(user_); }

  sysc_fn fn_;
  void* user_;
};

}  // namespace

// ---------------------------------------------------------------------------
// 时钟、事件、追踪文件
// ---------------------------------------------------------------------------

struct sysc_clock {
  sc_core::sc_clock clk;

  sysc_clock(const char* name, const sc_core::sc_time& period, double duty_cycle,
             const sc_core::sc_time& start, bool posedge_first)
      : clk(name, period, duty_cycle, start, posedge_first) {}
};

struct sysc_trace_file {
  sc_core::sc_trace_file* file;
};

// ---------------------------------------------------------------------------
// TLM-2.0：目标端与发起端
// ---------------------------------------------------------------------------

namespace {

// tlm_phase 在 SystemC 2.x 是枚举，3.x 是带 operator unsigned int 的类。
int phase_to_int(const tlm::tlm_phase& phase) {
  return static_cast<int>(static_cast<unsigned int>(phase));
}

void assign_phase(tlm::tlm_phase& phase, int code) {
#if SC_VERSION_MAJOR >= 3
  phase = static_cast<tlm::tlm_phase_enum>(code);
#else
  phase = static_cast<tlm::tlm_phase>(code);
#endif
}

}  // namespace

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

  explicit sysc_tlm_target(sc_core::sc_module_name name)
      : sc_core::sc_module(name), socket("socket") {
    socket.bind(*this);
  }

  void b_transport(tlm::tlm_generic_payload& txn,
                   sc_core::sc_time& delay) override {
    double seconds = delay.to_seconds();
    if (b_transport_fn != nullptr) {
      b_transport_fn(b_transport_user,
                     reinterpret_cast<sysc_tlm_payload*>(&txn), &seconds);
    }
    delay = sc_core::sc_time(seconds, sc_core::SC_SEC);
  }

  tlm::tlm_sync_enum nb_transport_fw(tlm::tlm_generic_payload& txn,
                                     tlm::tlm_phase& phase,
                                     sc_core::sc_time& delay) override {
    if (nb_fw_fn == nullptr) {
      return tlm::TLM_ACCEPTED;
    }
    int phase_code = phase_to_int(phase);
    double seconds = delay.to_seconds();
    int sync = nb_fw_fn(nb_fw_user, reinterpret_cast<sysc_tlm_payload*>(&txn),
                        &phase_code, &seconds);
    assign_phase(phase, phase_code);
    delay = sc_core::sc_time(seconds, sc_core::SC_SEC);
    return static_cast<tlm::tlm_sync_enum>(sync);
  }

  bool get_direct_mem_ptr(tlm::tlm_generic_payload& txn,
                          tlm::tlm_dmi& dmi_data) override {
    if (dmi_fn == nullptr) {
      return false;
    }
    sysc_tlm_dmi dmi{};
    if (dmi_fn(dmi_user, reinterpret_cast<sysc_tlm_payload*>(&txn), &dmi) == 0) {
      return false;
    }
    dmi_data.set_start_address(dmi.start_address);
    dmi_data.set_end_address(dmi.end_address);
    dmi_data.set_dmi_ptr(dmi.pointer);
    if (dmi.read_allowed != 0 && dmi.write_allowed != 0) {
      dmi_data.allow_read_write();
    } else if (dmi.read_allowed != 0) {
      dmi_data.allow_read();
    } else if (dmi.write_allowed != 0) {
      dmi_data.allow_write();
    } else {
      dmi_data.allow_none();
    }
    dmi_data.set_read_latency(sc_core::sc_time(dmi.read_latency_s,
                                               sc_core::SC_SEC));
    dmi_data.set_write_latency(sc_core::sc_time(dmi.write_latency_s,
                                                sc_core::SC_SEC));
    return true;
  }

  unsigned int transport_dbg(tlm::tlm_generic_payload& txn) override {
    if (dbg_fn == nullptr) {
      return 0;
    }
    return dbg_fn(dbg_user, reinterpret_cast<sysc_tlm_payload*>(&txn));
  }
};

struct sysc_tlm_initiator : sc_core::sc_module, tlm::tlm_bw_transport_if<> {
  tlm::tlm_initiator_socket<32> socket;

  sysc_tlm_nb_transport_fn nb_bw_fn = nullptr;
  void* nb_bw_user = nullptr;
  sysc_tlm_invalidate_dmi_fn invalidate_fn = nullptr;
  void* invalidate_user = nullptr;

  explicit sysc_tlm_initiator(sc_core::sc_module_name name)
      : sc_core::sc_module(name), socket("socket") {
    socket.bind(*this);
  }

  tlm::tlm_sync_enum nb_transport_bw(tlm::tlm_generic_payload& txn,
                                     tlm::tlm_phase& phase,
                                     sc_core::sc_time& delay) override {
    if (nb_bw_fn == nullptr) {
      return tlm::TLM_ACCEPTED;
    }
    int phase_code = phase_to_int(phase);
    double seconds = delay.to_seconds();
    int sync = nb_bw_fn(nb_bw_user, reinterpret_cast<sysc_tlm_payload*>(&txn),
                        &phase_code, &seconds);
    assign_phase(phase, phase_code);
    delay = sc_core::sc_time(seconds, sc_core::SC_SEC);
    return static_cast<tlm::tlm_sync_enum>(sync);
  }

  void invalidate_direct_mem_ptr(sc_dt::uint64 start,
                                 sc_dt::uint64 end) override {
    if (invalidate_fn != nullptr) {
      invalidate_fn(invalidate_user, static_cast<uint64_t>(start),
                    static_cast<uint64_t>(end));
    }
  }
};

// ---------------------------------------------------------------------------
// 端口、FIFO、同步原语、进程句柄、analysis、quantum keeper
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
    auto& sig = as_typed<T>(signal)->sig;
    if (in != nullptr) {
      in->bind(sig);
    } else if (out != nullptr) {
      out->bind(sig);
    } else {
      inout->bind(sig);
    }
  }
};

struct sysc_fifo {
  virtual ~sysc_fifo() = default;
  virtual int num_available() const = 0;
  virtual int num_free() const = 0;
};

template <typename T>
struct sysc_fifo_impl : sysc_fifo {
  tlm::tlm_fifo<T> fifo;

  sysc_fifo_impl(const char* name, int size) : fifo(name, size) {}

  int num_available() const override { return fifo.used(); }
  int num_free() const override {
    return fifo.size() < 0 ? -1 : fifo.size() - fifo.used();
  }
};

struct sysc_mutex {
  sc_core::sc_mutex mutex;
  explicit sysc_mutex(const char* name) : mutex(name) {}
};

struct sysc_semaphore {
  sc_core::sc_semaphore semaphore;
  sysc_semaphore(const char* name, int initial) : semaphore(name, initial) {}
};

struct sysc_process {
  sc_core::sc_process_handle handle;
};

namespace {

struct sysc_spawn_callable {
  sysc_fn fn;
  void* user;

  void operator()() { fn(user); }
};

const sc_core::sc_object* as_object(const sysc_object* object) {
  return reinterpret_cast<const sc_core::sc_object*>(object);
}

double time_in_unit(const sc_core::sc_time& time, sysc_time_unit unit) {
  return time.to_seconds() / unit_seconds(unit);
}

}  // namespace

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

struct sysc_quantum_keeper {
  tlm_utils::tlm_quantumkeeper keeper;
};

// ---------------------------------------------------------------------------
// 与 C++ 模型按层次名互操作
// ---------------------------------------------------------------------------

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

// ---------------------------------------------------------------------------
// 对外 C 接口
// ---------------------------------------------------------------------------

extern "C" {

const char* sysc_version(void) { return sc_core::sc_version(); }

double sysc_time_resolution_seconds(void) {
  return sc_core::sc_get_time_resolution().to_seconds();
}

void sysc_set_time_resolution(double value, sysc_time_unit unit) {
  sc_core::sc_set_time_resolution(value, to_unit(unit));
}

void sysc_start(double value, sysc_time_unit unit) {
  sc_core::sc_start(to_time(value, unit));
}

void sysc_start_delta(void) { sc_core::sc_start(sc_core::SC_ZERO_TIME); }

void sysc_stop(void) { sc_core::sc_stop(); }

void sysc_pause(void) { sc_core::sc_pause(); }

int sysc_is_running(void) {
  return sc_core::sc_is_running() ? 1 : 0;
}

uint64_t sysc_delta_count(void) {
  return static_cast<uint64_t>(sc_core::sc_delta_count());
}

double sysc_now(sysc_time_unit unit) {
  return sc_core::sc_time_stamp().to_seconds() / unit_seconds(unit);
}

char* sysc_time_stamp_string(void) {
  return duplicate_string(sc_core::sc_time_stamp().to_string());
}

void sysc_string_free(char* value) { std::free(value); }

sysc_module* sysc_module_new(const char* name) {
  sc_core::sc_module_name module_name(name);
  return new sysc_module(module_name);
}

const char* sysc_module_name(const sysc_module* module) {
  return module->name();
}

void sysc_module_add_method(sysc_module* /*module*/, const char* name,
                            sysc_fn fn, void* user, int dont_initialize,
                            const sysc_event* const* events,
                            size_t event_count) {
  // 进程宿主模块自注册到当前层次结构中。
  sc_core::sc_module_name host_name(sc_core::sc_gen_unique_name(name));
  new sysc_method_host(host_name, fn, user, events, event_count,
                       dont_initialize != 0);
}

void sysc_module_add_thread(sysc_module* /*module*/, const char* name,
                            sysc_fn fn, void* user,
                            const sysc_event* const* events,
                            size_t event_count) {
  sc_core::sc_module_name host_name(sc_core::sc_gen_unique_name(name));
  new sysc_thread_host(host_name, fn, user, events, event_count);
}

void sysc_wait_time(double value, sysc_time_unit unit) {
  sc_core::wait(to_time(value, unit), sc_core::sc_get_curr_simcontext());
}

void sysc_wait_event(const sysc_event* event) {
  sc_core::wait(*event, sc_core::sc_get_curr_simcontext());
}

int sysc_wait_timeout(const sysc_event* event, double value,
                      sysc_time_unit unit) {
  sc_core::wait(to_time(value, unit), *event,
                sc_core::sc_get_curr_simcontext());
  return event->triggered() ? 1 : 0;
}

void sysc_wait_delta(int cycles) {
  sc_core::wait(cycles, sc_core::sc_get_curr_simcontext());
}

sysc_signal* sysc_signal_bool_new(const char* name, int initial) {
  return new sysc_signal_bool(name, initial != 0);
}

int sysc_signal_bool_read(const sysc_signal* signal) {
  return as_bool(signal)->sig.read() ? 1 : 0;
}

void sysc_signal_bool_write(sysc_signal* signal, int value) {
  as_bool(signal)->sig.write(value != 0);
}

sysc_signal* sysc_signal_int32_new(const char* name, int32_t initial) {
  return new sysc_signal_impl<int32_t>(name, initial);
}

int32_t sysc_signal_int32_read(const sysc_signal* signal) {
  return as_typed<int32_t>(signal)->sig.read();
}

void sysc_signal_int32_write(sysc_signal* signal, int32_t value) {
  as_typed<int32_t>(signal)->sig.write(value);
}

sysc_signal* sysc_signal_uint32_new(const char* name, uint32_t initial) {
  return new sysc_signal_impl<uint32_t>(name, initial);
}

uint32_t sysc_signal_uint32_read(const sysc_signal* signal) {
  return as_typed<uint32_t>(signal)->sig.read();
}

void sysc_signal_uint32_write(sysc_signal* signal, uint32_t value) {
  as_typed<uint32_t>(signal)->sig.write(value);
}

sysc_signal* sysc_signal_int64_new(const char* name, int64_t initial) {
  return new sysc_signal_impl<int64_t>(name, initial);
}

int64_t sysc_signal_int64_read(const sysc_signal* signal) {
  return as_typed<int64_t>(signal)->sig.read();
}

void sysc_signal_int64_write(sysc_signal* signal, int64_t value) {
  as_typed<int64_t>(signal)->sig.write(value);
}

sysc_signal* sysc_signal_uint64_new(const char* name, uint64_t initial) {
  return new sysc_signal_impl<uint64_t>(name, initial);
}

uint64_t sysc_signal_uint64_read(const sysc_signal* signal) {
  return as_typed<uint64_t>(signal)->sig.read();
}

void sysc_signal_uint64_write(sysc_signal* signal, uint64_t value) {
  as_typed<uint64_t>(signal)->sig.write(value);
}

sysc_signal* sysc_signal_float_new(const char* name, float initial) {
  return new sysc_signal_impl<float>(name, initial);
}

float sysc_signal_float_read(const sysc_signal* signal) {
  return as_typed<float>(signal)->sig.read();
}

void sysc_signal_float_write(sysc_signal* signal, float value) {
  as_typed<float>(signal)->sig.write(value);
}

sysc_signal* sysc_signal_double_new(const char* name, double initial) {
  return new sysc_signal_impl<double>(name, initial);
}

double sysc_signal_double_read(const sysc_signal* signal) {
  return as_typed<double>(signal)->sig.read();
}

void sysc_signal_double_write(sysc_signal* signal, double value) {
  as_typed<double>(signal)->sig.write(value);
}

const sysc_event* sysc_signal_value_changed_event(const sysc_signal* signal) {
  return &signal->value_changed_event();
}

const sysc_event* sysc_signal_posedge_event(const sysc_signal* signal) {
  return signal->posedge_event();
}

const sysc_event* sysc_signal_negedge_event(const sysc_signal* signal) {
  return signal->negedge_event();
}

sysc_clock* sysc_clock_new(const char* name, double period,
                           sysc_time_unit period_unit, double duty_cycle,
                           double start, sysc_time_unit start_unit,
                           int posedge_first) {
  return new sysc_clock(name, to_time(period, period_unit), duty_cycle,
                        to_time(start, start_unit), posedge_first != 0);
}

int sysc_clock_read(const sysc_clock* clock) {
  return clock->clk.read() ? 1 : 0;
}

double sysc_clock_period_seconds(const sysc_clock* clock) {
  return clock->clk.period().to_seconds();
}

const sysc_event* sysc_clock_posedge_event(const sysc_clock* clock) {
  return &clock->clk.posedge_event();
}

const sysc_event* sysc_clock_negedge_event(const sysc_clock* clock) {
  return &clock->clk.negedge_event();
}

sysc_event* sysc_event_new(const char* name) {
  return new sc_core::sc_event(name);
}

const char* sysc_event_name(const sysc_event* event) {
  return event->name();
}

void sysc_event_notify(sysc_event* event) {
  const_cast<sc_core::sc_event*>(event)->notify();
}

void sysc_event_notify_delayed(sysc_event* event, double value,
                               sysc_time_unit unit) {
  const_cast<sc_core::sc_event*>(event)->notify(to_time(value, unit));
}

void sysc_event_cancel(sysc_event* event) {
  const_cast<sc_core::sc_event*>(event)->cancel();
}

void sysc_event_free(sysc_event* event) { delete event; }

sysc_trace_file* sysc_trace_file_new(const char* basename,
                                     sysc_time_unit unit) {
  sysc_trace_file* result = new sysc_trace_file();
  result->file = sc_core::sc_create_vcd_trace_file(basename);
  if (result->file != nullptr) {
    result->file->set_time_unit(1.0, to_unit(unit));
  }
  return result;
}

void sysc_trace_file_close(sysc_trace_file* file) {
  if (file == nullptr) {
    return;
  }
  if (file->file != nullptr) {
    sc_core::sc_close_vcd_trace_file(file->file);
  }
  delete file;
}

void sysc_trace_signal(sysc_trace_file* file, const sysc_signal* signal,
                       const char* name) {
  if (file == nullptr || file->file == nullptr) {
    return;
  }
  signal->trace(file->file, name);
}

void sysc_trace_clock(sysc_trace_file* file, const sysc_clock* clock,
                      const char* name) {
  if (file == nullptr || file->file == nullptr) {
    return;
  }
  sc_core::sc_trace(file->file, clock->clk, std::string(name));
}

// ---------------------------------------------------------------------------
// TLM-2.0
// ---------------------------------------------------------------------------

namespace {

tlm::tlm_generic_payload* as_gp(sysc_tlm_payload* payload) {
  return reinterpret_cast<tlm::tlm_generic_payload*>(payload);
}

const tlm::tlm_generic_payload* as_gp_const(const sysc_tlm_payload* payload) {
  return reinterpret_cast<const tlm::tlm_generic_payload*>(payload);
}

}  // namespace

sysc_tlm_payload* sysc_tlm_payload_new(void) {
  return reinterpret_cast<sysc_tlm_payload*>(new tlm::tlm_generic_payload());
}

void sysc_tlm_payload_free(sysc_tlm_payload* payload) {
  delete as_gp(payload);
}

void sysc_tlm_payload_reset(sysc_tlm_payload* payload) {
  as_gp(payload)->reset();
}

int sysc_tlm_payload_command(const sysc_tlm_payload* payload) {
  return static_cast<int>(as_gp_const(payload)->get_command());
}

void sysc_tlm_payload_set_command(sysc_tlm_payload* payload, int command) {
  as_gp(payload)->set_command(static_cast<tlm::tlm_command>(command));
}

uint64_t sysc_tlm_payload_address(const sysc_tlm_payload* payload) {
  return static_cast<uint64_t>(as_gp_const(payload)->get_address());
}

void sysc_tlm_payload_set_address(sysc_tlm_payload* payload,
                                  uint64_t address) {
  as_gp(payload)->set_address(static_cast<sc_dt::uint64>(address));
}

unsigned char* sysc_tlm_payload_data(sysc_tlm_payload* payload) {
  return as_gp(payload)->get_data_ptr();
}

unsigned int sysc_tlm_payload_data_length(const sysc_tlm_payload* payload) {
  return as_gp_const(payload)->get_data_length();
}

void sysc_tlm_payload_set_data(sysc_tlm_payload* payload, unsigned char* data,
                               unsigned int length) {
  as_gp(payload)->set_data_ptr(data);
  as_gp(payload)->set_data_length(length);
}

unsigned int sysc_tlm_payload_streaming_width(
    const sysc_tlm_payload* payload) {
  return as_gp_const(payload)->get_streaming_width();
}

void sysc_tlm_payload_set_streaming_width(sysc_tlm_payload* payload,
                                          unsigned int width) {
  as_gp(payload)->set_streaming_width(width);
}

unsigned char* sysc_tlm_payload_byte_enable(sysc_tlm_payload* payload) {
  return as_gp(payload)->get_byte_enable_ptr();
}

unsigned int sysc_tlm_payload_byte_enable_length(
    const sysc_tlm_payload* payload) {
  return as_gp_const(payload)->get_byte_enable_length();
}

void sysc_tlm_payload_set_byte_enable(sysc_tlm_payload* payload,
                                      unsigned char* enable,
                                      unsigned int length) {
  as_gp(payload)->set_byte_enable_ptr(enable);
  as_gp(payload)->set_byte_enable_length(length);
}

int sysc_tlm_payload_response(const sysc_tlm_payload* payload) {
  return static_cast<int>(as_gp_const(payload)->get_response_status());
}

void sysc_tlm_payload_set_response(sysc_tlm_payload* payload, int response) {
  as_gp(payload)->set_response_status(
      static_cast<tlm::tlm_response_status>(response));
}

int sysc_tlm_payload_dmi_allowed(const sysc_tlm_payload* payload) {
  return as_gp_const(payload)->is_dmi_allowed() ? 1 : 0;
}

void sysc_tlm_payload_set_dmi_allowed(sysc_tlm_payload* payload, int allowed) {
  as_gp(payload)->set_dmi_allowed(allowed != 0);
}

sysc_tlm_target* sysc_tlm_target_new(const char* name) {
  sc_core::sc_module_name module_name(sc_core::sc_gen_unique_name(name));
  return new sysc_tlm_target(module_name);
}

const char* sysc_tlm_target_name(const sysc_tlm_target* target) {
  return target->name();
}

void sysc_tlm_target_set_b_transport(sysc_tlm_target* target,
                                     sysc_tlm_b_transport_fn function,
                                     void* user) {
  target->b_transport_fn = function;
  target->b_transport_user = user;
}

void sysc_tlm_target_set_nb_transport_fw(sysc_tlm_target* target,
                                         sysc_tlm_nb_transport_fn function,
                                         void* user) {
  target->nb_fw_fn = function;
  target->nb_fw_user = user;
}

void sysc_tlm_target_set_get_dmi(sysc_tlm_target* target,
                                 sysc_tlm_get_dmi_fn function, void* user) {
  target->dmi_fn = function;
  target->dmi_user = user;
}

void sysc_tlm_target_set_transport_dbg(sysc_tlm_target* target,
                                       sysc_tlm_transport_dbg_fn function,
                                       void* user) {
  target->dbg_fn = function;
  target->dbg_user = user;
}

sysc_tlm_initiator* sysc_tlm_initiator_new(const char* name) {
  sc_core::sc_module_name module_name(sc_core::sc_gen_unique_name(name));
  return new sysc_tlm_initiator(module_name);
}

const char* sysc_tlm_initiator_name(const sysc_tlm_initiator* initiator) {
  return initiator->name();
}

void sysc_tlm_initiator_set_nb_transport_bw(
    sysc_tlm_initiator* initiator, sysc_tlm_nb_transport_fn function,
    void* user) {
  initiator->nb_bw_fn = function;
  initiator->nb_bw_user = user;
}

void sysc_tlm_initiator_set_invalidate_dmi(
    sysc_tlm_initiator* initiator, sysc_tlm_invalidate_dmi_fn function,
    void* user) {
  initiator->invalidate_fn = function;
  initiator->invalidate_user = user;
}

void sysc_tlm_bind(sysc_tlm_initiator* initiator, sysc_tlm_target* target) {
  initiator->socket.bind(target->socket);
}

void sysc_tlm_initiator_b_transport(sysc_tlm_initiator* initiator,
                                    sysc_tlm_payload* payload,
                                    double* delay_s) {
  sc_core::sc_time delay(*delay_s, sc_core::SC_SEC);
  initiator->socket->b_transport(*as_gp(payload), delay);
  *delay_s = delay.to_seconds();
}

int sysc_tlm_initiator_nb_transport_fw(sysc_tlm_initiator* initiator,
                                      sysc_tlm_payload* payload, int* phase,
                                      double* delay_s) {
  sc_core::sc_time delay(*delay_s, sc_core::SC_SEC);
  tlm::tlm_phase tlm_phase_value;
  assign_phase(tlm_phase_value, *phase);
  tlm::tlm_sync_enum sync = initiator->socket->nb_transport_fw(
      *as_gp(payload), tlm_phase_value, delay);
  *phase = phase_to_int(tlm_phase_value);
  *delay_s = delay.to_seconds();
  return static_cast<int>(sync);
}

unsigned int sysc_tlm_initiator_transport_dbg(sysc_tlm_initiator* initiator,
                                              sysc_tlm_payload* payload) {
  return initiator->socket->transport_dbg(*as_gp(payload));
}

int sysc_tlm_initiator_get_dmi(sysc_tlm_initiator* initiator,
                               sysc_tlm_payload* payload, sysc_tlm_dmi* dmi) {
  tlm::tlm_dmi result;
  if (!initiator->socket->get_direct_mem_ptr(*as_gp(payload), result)) {
    return 0;
  }
  dmi->start_address = static_cast<uint64_t>(result.get_start_address());
  dmi->end_address = static_cast<uint64_t>(result.get_end_address());
  dmi->pointer = result.get_dmi_ptr();
  dmi->read_allowed = result.is_read_allowed() ? 1 : 0;
  dmi->write_allowed = result.is_write_allowed() ? 1 : 0;
  dmi->read_latency_s = result.get_read_latency().to_seconds();
  dmi->write_latency_s = result.get_write_latency().to_seconds();
  return 1;
}

// ---------------------------------------------------------------------------
// 端口
// ---------------------------------------------------------------------------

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

// ---------------------------------------------------------------------------
// FIFO（sc_fifo / tlm_fifo）
// ---------------------------------------------------------------------------

#define SYSC_FIFO_IMPL(SUFFIX, TYPE)                                           \
  sysc_fifo* sysc_fifo_##SUFFIX##_new(const char* name, int size) {            \
    return new sysc_fifo_impl<TYPE>(name, size);                               \
  }                                                                            \
  TYPE sysc_fifo_##SUFFIX##_read(sysc_fifo* fifo) {                            \
    return static_cast<sysc_fifo_impl<TYPE>*>(fifo)->fifo.get();              \
  }                                                                            \
  void sysc_fifo_##SUFFIX##_write(sysc_fifo* fifo, TYPE value) {               \
    static_cast<sysc_fifo_impl<TYPE>*>(fifo)->fifo.put(value);               \
  }                                                                            \
  int sysc_fifo_##SUFFIX##_nb_read(sysc_fifo* fifo, TYPE* value) {             \
    return static_cast<sysc_fifo_impl<TYPE>*>(fifo)->fifo.nb_get(*value) ? 1  \
                                                                          : 0; \
  }                                                                            \
  int sysc_fifo_##SUFFIX##_nb_write(sysc_fifo* fifo, TYPE value) {             \
    return static_cast<sysc_fifo_impl<TYPE>*>(fifo)->fifo.nb_put(value) ? 1  \
                                                                          : 0; \
  }                                                                            \
  int sysc_fifo_##SUFFIX##_peek(sysc_fifo* fifo, TYPE* value) {                \
    *value = static_cast<sysc_fifo_impl<TYPE>*>(fifo)->fifo.peek();            \
    return 1;                                                                  \
  }                                                                            \
  int sysc_fifo_##SUFFIX##_nb_peek(sysc_fifo* fifo, TYPE* value) {             \
    return static_cast<sysc_fifo_impl<TYPE>*>(fifo)->fifo.nb_peek(*value) ? 1  \
                                                                          : 0; \
  }

SYSC_FIFO_IMPL(int32, int32_t)
SYSC_FIFO_IMPL(uint32, uint32_t)
SYSC_FIFO_IMPL(int64, int64_t)
SYSC_FIFO_IMPL(uint64, uint64_t)
SYSC_FIFO_IMPL(float, float)
SYSC_FIFO_IMPL(double, double)
#undef SYSC_FIFO_IMPL

sysc_fifo* sysc_fifo_bool_new(const char* name, int size) {
  return new sysc_fifo_impl<bool>(name, size);
}

int sysc_fifo_bool_read(sysc_fifo* fifo) {
  return static_cast<sysc_fifo_impl<bool>*>(fifo)->fifo.get() ? 1 : 0;
}

void sysc_fifo_bool_write(sysc_fifo* fifo, int value) {
  static_cast<sysc_fifo_impl<bool>*>(fifo)->fifo.put(value != 0);
}

int sysc_fifo_bool_nb_read(sysc_fifo* fifo, int* value) {
  bool data = false;
  if (!static_cast<sysc_fifo_impl<bool>*>(fifo)->fifo.nb_get(data)) {
    return 0;
  }
  *value = data ? 1 : 0;
  return 1;
}

int sysc_fifo_bool_nb_write(sysc_fifo* fifo, int value) {
  return static_cast<sysc_fifo_impl<bool>*>(fifo)->fifo.nb_put(value != 0) ? 1
                                                                            : 0;
}

int sysc_fifo_bool_peek(sysc_fifo* fifo, int* value) {
  *value = static_cast<sysc_fifo_impl<bool>*>(fifo)->fifo.peek() ? 1 : 0;
  return 1;
}

int sysc_fifo_bool_nb_peek(sysc_fifo* fifo, int* value) {
  bool data = false;
  if (!static_cast<sysc_fifo_impl<bool>*>(fifo)->fifo.nb_peek(data)) {
    return 0;
  }
  *value = data ? 1 : 0;
  return 1;
}

int sysc_fifo_num_available(const sysc_fifo* fifo) {
  return fifo->num_available();
}

int sysc_fifo_num_free(const sysc_fifo* fifo) {
  return fifo->num_free();
}

// ---------------------------------------------------------------------------
// 同步原语与事件组合
// ---------------------------------------------------------------------------

sysc_mutex* sysc_mutex_new(const char* name) { return new sysc_mutex(name); }

void sysc_mutex_lock(sysc_mutex* mutex) { mutex->mutex.lock(); }

void sysc_mutex_unlock(sysc_mutex* mutex) { mutex->mutex.unlock(); }

int sysc_mutex_trylock(sysc_mutex* mutex) {
  return mutex->mutex.trylock() ? 1 : 0;
}

sysc_semaphore* sysc_semaphore_new(const char* name, int initial) {
  return new sysc_semaphore(name, initial);
}

void sysc_semaphore_wait(sysc_semaphore* semaphore) {
  semaphore->semaphore.wait();
}

void sysc_semaphore_post(sysc_semaphore* semaphore) {
  semaphore->semaphore.post();
}

int sysc_semaphore_trywait(sysc_semaphore* semaphore) {
  return semaphore->semaphore.trywait() ? 1 : 0;
}

int sysc_semaphore_get_value(const sysc_semaphore* semaphore) {
  return semaphore->semaphore.get_value();
}

void sysc_wait_all(const sysc_event* const* events, size_t count) {
  sc_core::sc_event_and_list list;
  for (size_t i = 0; i < count; ++i) {
    list &= *events[i];
  }
  sc_core::wait(list, sc_core::sc_get_curr_simcontext());
}

void sysc_wait_any(const sysc_event* const* events, size_t count) {
  sc_core::sc_event_or_list list;
  for (size_t i = 0; i < count; ++i) {
    list |= *events[i];
  }
  sc_core::wait(list, sc_core::sc_get_curr_simcontext());
}

int sysc_wait_all_timeout(const sysc_event* const* events, size_t count,
                          double value, sysc_time_unit unit) {
  sc_core::sc_event_and_list list;
  for (size_t i = 0; i < count; ++i) {
    list &= *events[i];
  }
  sc_core::wait(to_time(value, unit), list, sc_core::sc_get_curr_simcontext());
  return 0;
}

int sysc_wait_any_timeout(const sysc_event* const* events, size_t count,
                          double value, sysc_time_unit unit) {
  sc_core::sc_event_or_list list;
  for (size_t i = 0; i < count; ++i) {
    list |= *events[i];
  }
  sc_core::wait(to_time(value, unit), list, sc_core::sc_get_curr_simcontext());
  return 0;
}

// ---------------------------------------------------------------------------
// 进程句柄与动态进程
// ---------------------------------------------------------------------------

sysc_process* sysc_current_process(void) {
  return new sysc_process{sc_core::sc_get_current_process_handle()};
}

sysc_process* sysc_spawn_thread(const char* name, sysc_fn fn, void* user) {
  // sc_spawn 接受任意带 operator() 的对象，无需 sc_bind（兼容 2.3.x / 3.x）。
  sc_core::sc_process_handle handle =
      sc_core::sc_spawn(sysc_spawn_callable{fn, user}, name);
  return new sysc_process{handle};
}

const char* sysc_process_name(const sysc_process* process) {
  return process->handle.name();
}

void sysc_process_suspend(sysc_process* process) { process->handle.suspend(); }

void sysc_process_resume(sysc_process* process) { process->handle.resume(); }

void sysc_process_kill(sysc_process* process) { process->handle.kill(); }

void sysc_process_reset(sysc_process* process) { process->handle.reset(); }

// ---------------------------------------------------------------------------
// 层次结构
// ---------------------------------------------------------------------------

size_t sysc_top_level_count(void) {
  return sc_core::sc_get_top_level_objects().size();
}

const sysc_object* sysc_top_level_at(size_t index) {
  const auto& objects = sc_core::sc_get_top_level_objects();
  if (index >= objects.size()) {
    return nullptr;
  }
  return reinterpret_cast<const sysc_object*>(objects[index]);
}

const sysc_object* sysc_find_object(const char* name) {
  return reinterpret_cast<const sysc_object*>(sc_core::sc_find_object(name));
}

const char* sysc_object_name(const sysc_object* object) {
  return as_object(object)->name();
}

const char* sysc_object_basename(const sysc_object* object) {
  return as_object(object)->basename();
}

const char* sysc_object_kind(const sysc_object* object) {
  return as_object(object)->kind();
}

size_t sysc_object_child_count(const sysc_object* object) {
  return as_object(object)->get_child_objects().size();
}

const sysc_object* sysc_object_child(const sysc_object* object, size_t index) {
  const auto& children = as_object(object)->get_child_objects();
  if (index >= children.size()) {
    return nullptr;
  }
  return reinterpret_cast<const sysc_object*>(children[index]);
}

// ---------------------------------------------------------------------------
// 报告
// ---------------------------------------------------------------------------

void sysc_report(int severity, const char* id, const char* message) {
  sc_core::sc_severity level = sc_core::SC_INFO;
  switch (severity) {
    case 1:
      level = sc_core::SC_WARNING;
      break;
    case 2:
      level = sc_core::SC_ERROR;
      break;
    case 3:
      level = sc_core::SC_FATAL;
      break;
    default:
      break;
  }
  sc_core::sc_report_handler::report(level, id, message, "rust", 0);
}

// ---------------------------------------------------------------------------
// TLM-1 analysis
// ---------------------------------------------------------------------------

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

// ---------------------------------------------------------------------------
// TLM 时间解耦与负载生命周期
// ---------------------------------------------------------------------------

sysc_quantum_keeper* sysc_quantum_keeper_new(void) {
  return new sysc_quantum_keeper();
}

void sysc_quantum_keeper_set_global_quantum(sysc_quantum_keeper* keeper,
                                            double value,
                                            sysc_time_unit unit) {
  keeper->keeper.set_global_quantum(to_time(value, unit));
}

void sysc_quantum_keeper_reset(sysc_quantum_keeper* keeper) {
  keeper->keeper.reset();
}

void sysc_quantum_keeper_inc(sysc_quantum_keeper* keeper, double value,
                             sysc_time_unit unit) {
  keeper->keeper.inc(to_time(value, unit));
}

void sysc_quantum_keeper_sync(sysc_quantum_keeper* keeper) {
  keeper->keeper.sync();
}

double sysc_quantum_keeper_local_time(const sysc_quantum_keeper* keeper,
                                      sysc_time_unit unit) {
  return time_in_unit(keeper->keeper.get_local_time(), unit);
}

double sysc_quantum_keeper_current_time(const sysc_quantum_keeper* keeper,
                                        sysc_time_unit unit) {
  return time_in_unit(keeper->keeper.get_current_time(), unit);
}

void sysc_tlm_payload_acquire(sysc_tlm_payload* payload) {
  as_gp(payload)->acquire();
}

void sysc_tlm_payload_release(sysc_tlm_payload* payload) {
  as_gp(payload)->release();
}

int sysc_tlm_payload_ref_count(const sysc_tlm_payload* payload) {
  return as_gp_const(payload)->get_ref_count();
}

// ---------------------------------------------------------------------------
// 与 C++ 模型互操作
// ---------------------------------------------------------------------------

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

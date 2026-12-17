// systemc-sys: 模块、进程、等待与进程句柄的 C 接口实现。

#include "systemc_shim_internal.h"

#include <systemc>
#include <sysc/kernel/sc_spawn.h>

using namespace sysc_shim;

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

// sc_spawn 接受任意带 operator() 的对象，无需 sc_bind（兼容 2.3.x / 3.x）。
struct sysc_spawn_callable {
  sysc_fn fn;
  void* user;

  void operator()() { fn(user); }
};

}  // namespace

struct sysc_process {
  sc_core::sc_process_handle handle;
};

extern "C" {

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

sysc_process* sysc_current_process(void) {
  return new sysc_process{sc_core::sc_get_current_process_handle()};
}

sysc_process* sysc_spawn_thread(const char* name, sysc_fn fn, void* user) {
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

}  // extern "C"

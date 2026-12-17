// systemc-sys: 同步原语（mutex/semaphore）与事件组合等待的 C 接口实现。

#include "systemc_shim_internal.h"

#include <systemc>

using namespace sysc_shim;

struct sysc_mutex {
  sc_core::sc_mutex mutex;
  explicit sysc_mutex(const char* name) : mutex(name) {}
};

struct sysc_semaphore {
  sc_core::sc_semaphore semaphore;
  sysc_semaphore(const char* name, int initial) : semaphore(name, initial) {}
};

extern "C" {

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

}  // extern "C"

// systemc-sys: 时钟、独立事件与 VCD 波形追踪的 C 接口实现。

#include "systemc_shim_internal.h"

#include <systemc>

#include <string>

using namespace sysc_shim;

extern "C" {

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

}  // extern "C"

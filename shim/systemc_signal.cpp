// systemc-sys: 信号（按值类型区分）的 C 接口实现。

#include "systemc_shim_internal.h"

using namespace sysc_shim;

extern "C" {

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

}  // extern "C"

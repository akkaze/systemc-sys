// systemc-sys: 仿真控制、时间查询与报告。
//
// 对外的 C 接口集中在 systemc_shim.h，这里只实现与 sc_start/sc_stop、
// 时间分辨率、仿真时间字符串相关的部分。

#include "systemc_shim_internal.h"

#include <systemc>

#include <cstdio>

// SystemC 自带的 main() 会调用 sc_main，共享版库在链接期要求该符号存在。
// Rust 程序以 Rust 的 main 为入口，这里提供一个不会被调用的占位实现。
extern "C" int sc_main(int, char**) { return 0; }

using namespace sysc_shim;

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

}  // extern "C"

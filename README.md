# systemc-sys

English | [简体中文](README.zh-CN.md)

[![crates.io](https://img.shields.io/crates/v/systemc-sys.svg)](https://crates.io/crates/systemc-sys)
[![docs.rs](https://img.shields.io/docsrs/systemc-sys)](https://docs.rs/systemc-sys)
[![license](https://img.shields.io/badge/license-MIT-blue.svg)](LICENSE)

Low-level Rust FFI bindings for the [Accellera SystemC](https://github.com/accellera-official/systemc)
C++ simulation kernel.

SystemC exposes a template-heavy C++ API that `bindgen` cannot bind directly, so this
crate ships a small `extern "C"` facade (`shim/`) plus hand-written declarations.
It is the foundation of the safe [`systemc-rs`](https://crates.io/crates/systemc-rs) wrapper;
most users should depend on `systemc-rs` instead.

## Features

- Simulation control: `sc_start`, `sc_stop`, pause, delta cycles, time resolution, `sc_time_stamp`
- Modules and processes: `SC_METHOD` / `SC_THREAD` backed by Rust closures, dynamic sensitivity lists
- Signals: `bool`, `i32`, `u32`, `i64`, `u64`, `f32`, `f64`; edge events for `bool`
- Clocks, standalone events, VCD tracing
- TLM-2.0: generic payload, target/initiator sockets, `b_transport`, `nb_transport_fw/bw`,
  DMI (`get_direct_mem_ptr` / `invalidate_direct_mem_ptr`), debug transport, payload
  reference counting
- Ports: `sc_in` / `sc_out` / `sc_inout` with signal binding
- FIFO channels: `sc_fifo` / `tlm_fifo` semantics, blocking and non-blocking access, peek
- Synchronization: `sc_mutex`, `sc_semaphore`, event and/or lists
- Process handles: `sc_get_current_process_handle`, `sc_spawn`, `suspend` / `resume` /
  `kill` / `reset`
- Hierarchy and reporting: `sc_object` traversal, `sc_find_object`, `sc_report`
- TLM-1: analysis ports/subscribers and `tlm_utils::tlm_quantumkeeper`
- Interop with existing C++ SystemC modules by hierarchical name:
  `sysc_tlm_initiator_bind_external` / `sysc_tlm_target_bind_external`,
  `sysc_signal_*_bind_external_port`, `sysc_port_*_bind_external_signal`,
  `sysc_clock_bind_external_port` (`sysc_bind_status` reports the result)

## Requirements

- Rust 1.70+
- A C++17 compiler
- SystemC 2.3.x or 3.0.x development files

`build.rs` locates SystemC in this order:

1. `SYSTEMC_HOME` (optionally `SYSTEMC_INCLUDE_DIR` / `SYSTEMC_LIB_DIR`)
2. the vendored submodule at `third_party/systemc` (built as a static library with CMake)
3. `pkg-config systemc`

Prebuilt SystemC libraries are supported: the shim defines `SC_DISABLE_API_VERSION_CHECK`
(SystemC encodes the C++ standard into its API version symbol) and provides a `sc_main`
stub. The library itself must be built with C++11 or newer.

The crate declares `links = "systemc"` and exports the resolved paths as
`DEP_SYSTEMC_INCLUDE` / `DEP_SYSTEMC_LIBDIR`, so a downstream `build.rs` can compile
its own C++ models against the very same SystemC headers.

## Usage

```rust
use std::ffi::CStr;
use systemc_sys as ffi;

unsafe {
    println!("SystemC {}", CStr::from_ptr(ffi::sysc_version()).to_string_lossy());
    ffi::sysc_start(100.0, ffi::SYSC_NS); // run for 100 ns
}
```

Most projects should use the safe wrapper:

```toml
[dependencies]
systemc-rs = "0.3.0"
```

## Links

- Documentation: <https://akkaze.github.io/systemc-rs-docs/>
- Safe wrapper: <https://crates.io/crates/systemc-rs>
- Source: <https://github.com/akkaze/systemc-sys>

## License

MIT

# systemc-sys

[English](README.md) | 简体中文

[![crates.io](https://img.shields.io/crates/v/systemc-sys.svg)](https://crates.io/crates/systemc-sys)
[![docs.rs](https://img.shields.io/docsrs/systemc-sys)](https://docs.rs/systemc-sys)
[![license](https://img.shields.io/badge/license-MIT-blue.svg)](LICENSE)

Accellera SystemC C++ 仿真内核的底层 Rust FFI 绑定。

SystemC 的可编程接口是大量模板类，`bindgen` 无法直接生成可用绑定，因此本 crate
提供一层 `extern "C"` 门面（`shim/`）并手写声明。它是安全封装
[`systemc-rs`](https://crates.io/crates/systemc-rs) 的基础，通常应优先使用后者。

## 能力

- 仿真控制：`sc_start`、`sc_stop`、暂停、delta 周期、时间精度、`sc_time_stamp`
- 模块与进程：用 Rust 闭包承载 `SC_METHOD` / `SC_THREAD`，支持动态敏感表
- 信号：`bool`、`i32`、`u32`、`i64`、`u64`、`f32`、`f64`；`bool` 提供边沿事件
- 时钟、独立事件、VCD 波形追踪
- TLM-2.0：通用负载、target/initiator 套接字、`b_transport`、`nb_transport_fw/bw`、
  DMI（`get_direct_mem_ptr` / `invalidate_direct_mem_ptr`）、debug transport、负载引用计数
- 端口：`sc_in` / `sc_out` / `sc_inout`，支持信号绑定
- FIFO 通道：`sc_fifo` / `tlm_fifo` 语义，阻塞/非阻塞访问与 peek
- 同步：`sc_mutex`、`sc_semaphore`、事件 and/or 列表
- 进程句柄：`sc_get_current_process_handle`、`sc_spawn`、`suspend` / `resume` / `kill` / `reset`
- 层次与报告：`sc_object` 遍历、`sc_find_object`、`sc_report`
- TLM-1：analysis 端口/订阅者与 `tlm_utils::tlm_quantumkeeper`
- 按层次名与既有 C++ SystemC 模块互操作：
  `sysc_tlm_initiator_bind_external` / `sysc_tlm_target_bind_external`、
  `sysc_signal_*_bind_external_port`、`sysc_port_*_bind_external_signal`、
  `sysc_clock_bind_external_port`（由 `sysc_bind_status` 返回绑定结果）

## 环境要求

- Rust 1.70 及以上
- C++17 编译器
- SystemC 2.3.x 或 3.0.x 开发文件

`build.rs` 按以下顺序定位 SystemC：

1. `SYSTEMC_HOME`（可配合 `SYSTEMC_INCLUDE_DIR` / `SYSTEMC_LIB_DIR`）
2. 仓库内子仓 `third_party/systemc`（用 CMake 构建静态库）
3. `pkg-config systemc`

支持预编译的 SystemC：shim 定义了 `SC_DISABLE_API_VERSION_CHECK`（SystemC 会把
C++ 标准编码进 API 版本符号），并提供 `sc_main` 占位实现。SystemC 库本身需用
C++11 或更新标准构建。

本 crate 声明了 `links = "systemc"`，并把解析出的路径导出为
`DEP_SYSTEMC_INCLUDE` / `DEP_SYSTEMC_LIBDIR`，下游 `build.rs` 可以用同一套
SystemC 头文件编译自己的 C++ 模型。

## 用法

```rust
use std::ffi::CStr;
use systemc_sys as ffi;

unsafe {
    println!("SystemC {}", CStr::from_ptr(ffi::sysc_version()).to_string_lossy());
    ffi::sysc_start(100.0, ffi::SYSC_NS); // 推进 100 ns
}
```

实际项目建议使用安全封装：

```toml
[dependencies]
systemc-rs = "0.3.0"
```

## 链接

- 文档站：<https://akkaze.github.io/systemc-rs-docs/>
- 高层封装：<https://crates.io/crates/systemc-rs>
- 源码：<https://github.com/akkaze/systemc-sys>

## 许可

MIT

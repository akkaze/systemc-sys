//! `systemc-sys`：Accellera SystemC 仿真内核的底层 Rust FFI 绑定。
//!
//! 本 crate 只提供与 C ABI 一一对应的原始函数声明，安全封装见 `systemc-rs`。
//! SystemC 的可编程接口是 C++ 模板库，无法直接绑定，因此仓库内的
//! `shim/` 目录提供了一层 `extern "C"` 门面（按职责拆分为多个 `.cpp`，
//! 共享声明在 `shim/systemc_shim_internal.h`），本文件声明其 ABI。
//!
//! # 构建依赖
//!
//! 构建脚本按以下顺序定位 SystemC：
//!
//! 1. 环境变量 `SYSTEMC_HOME`（可选 `SYSTEMC_INCLUDE_DIR`、`SYSTEMC_LIB_DIR`）；
//! 2. 仓库内 `third_party/systemc` 子仓（CMake 构建静态库，推荐开发时使用）；
//! 3. 系统安装的 SystemC（`pkg-config systemc`）。
//!
//! # 生命周期
//!
//! SystemC 内核维护进程级全局状态：同一进程内只能进行一次完整仿真。
//! 所有 `*_new` 创建的对象由 C++ 侧持有，不提供释放接口（模块、信号等
//! 按 SystemC 的惯例与仿真进程同生命周期）。

#![allow(non_camel_case_types)]

use core::ffi::{c_char, c_double, c_float, c_int, c_void};

/// 时间单位，数值与 `sc_core::sc_time_unit` 一致。
#[repr(C)]
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum sysc_time_unit {
    SYSC_FS = 0,
    SYSC_PS = 1,
    SYSC_NS = 2,
    SYSC_US = 3,
    SYSC_MS = 4,
    SYSC_SEC = 5,
}

pub use sysc_time_unit::*;

/// 进程回调签名，`user` 指向调用方提供的上下文指针。
pub type sysc_fn = Option<unsafe extern "C" fn(user: *mut c_void)>;

macro_rules! opaque {
    ($($name:ident),* $(,)?) => {
        $(
            #[repr(C)]
            pub struct $name {
                _private: [u8; 0],
            }
        )*
    };
}

opaque!(
    sysc_module,
    sysc_signal,
    sysc_clock,
    sysc_trace_file,
    sysc_event,
    sysc_tlm_payload,
    sysc_tlm_initiator,
    sysc_tlm_target,
    sysc_tlm_custom_payload,
    sysc_tlm_custom_initiator,
    sysc_tlm_custom_target,
    sysc_port,
    sysc_fifo,
    sysc_mutex,
    sysc_semaphore,
    sysc_process,
    sysc_object,
    sysc_analysis_port,
    sysc_analysis_subscriber,
    sysc_quantum_keeper,
);

/// TLM-2.0 通用负载命令，数值与 `tlm_command` 一致。
#[repr(C)]
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum sysc_tlm_command {
    SYSC_TLM_READ = 0,
    SYSC_TLM_WRITE = 1,
    SYSC_TLM_IGNORE = 2,
}

/// TLM-2.0 响应状态，数值与 `tlm_response_status` 一致。
#[repr(C)]
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum sysc_tlm_response {
    SYSC_TLM_INCOMPLETE = 0,
    SYSC_TLM_OK = 1,
    SYSC_TLM_ADDRESS_ERROR = 2,
    SYSC_TLM_COMMAND_ERROR = 3,
    SYSC_TLM_BURST_ERROR = 4,
    SYSC_TLM_BYTE_ENABLE_ERROR = 5,
    SYSC_TLM_GENERIC_ERROR = 6,
}

/// TLM-2.0 协议阶段，数值与 `tlm_phase` 一致。
#[repr(C)]
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum sysc_tlm_phase {
    SYSC_TLM_UNINITIALIZED_PHASE = 0,
    SYSC_TLM_BEGIN_REQ = 1,
    SYSC_TLM_END_REQ = 2,
    SYSC_TLM_BEGIN_RESP = 3,
    SYSC_TLM_END_RESP = 4,
}

/// TLM-2.0 同步返回码，数值与 `tlm_sync_enum` 一致。
#[repr(C)]
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum sysc_tlm_sync {
    SYSC_TLM_ACCEPTED = 0,
    SYSC_TLM_UPDATED = 1,
    SYSC_TLM_COMPLETED = 2,
}

/// DMI 描述符的 C 镜像，时间单位为秒。
#[repr(C)]
#[derive(Debug, Clone, Copy)]
pub struct sysc_tlm_dmi {
    pub start_address: u64,
    pub end_address: u64,
    pub pointer: *mut u8,
    pub read_allowed: c_int,
    pub write_allowed: c_int,
    pub read_latency_s: c_double,
    pub write_latency_s: c_double,
}

/// TLM 回调：延迟参数以秒为单位，可被调用方修改。
pub type sysc_tlm_b_transport_fn = Option<
    unsafe extern "C" fn(user: *mut c_void, payload: *mut sysc_tlm_payload, delay_s: *mut c_double),
>;
pub type sysc_tlm_nb_transport_fn = Option<
    unsafe extern "C" fn(
        user: *mut c_void,
        payload: *mut sysc_tlm_payload,
        phase: *mut c_int,
        delay_s: *mut c_double,
    ) -> c_int,
>;
pub type sysc_tlm_get_dmi_fn = Option<
    unsafe extern "C" fn(
        user: *mut c_void,
        payload: *mut sysc_tlm_payload,
        dmi: *mut sysc_tlm_dmi,
    ) -> c_int,
>;
pub type sysc_tlm_transport_dbg_fn =
    Option<unsafe extern "C" fn(user: *mut c_void, payload: *mut sysc_tlm_payload) -> u32>;
pub type sysc_tlm_invalidate_dmi_fn =
    Option<unsafe extern "C" fn(user: *mut c_void, start: u64, end: u64)>;
pub type sysc_tlm_extension_clone_fn =
    Option<unsafe extern "C" fn(value: *const c_void) -> *mut c_void>;
pub type sysc_tlm_extension_free_fn = Option<unsafe extern "C" fn(value: *mut c_void)>;
pub type sysc_tlm_custom_b_transport_fn = Option<
    unsafe extern "C" fn(
        user: *mut c_void,
        payload: *mut sysc_tlm_custom_payload,
        delay_s: *mut c_double,
    ),
>;
pub type sysc_tlm_custom_nb_transport_fn = Option<
    unsafe extern "C" fn(
        user: *mut c_void,
        payload: *mut sysc_tlm_custom_payload,
        phase: *mut u32,
        delay_s: *mut c_double,
    ) -> c_int,
>;

extern "C" {
    // ---------- 版本 ----------
    pub fn sysc_version() -> *const c_char;

    // ---------- 时间与仿真控制 ----------
    pub fn sysc_time_resolution_seconds() -> c_double;
    pub fn sysc_set_time_resolution(value: c_double, unit: sysc_time_unit);

    pub fn sysc_start(value: c_double, unit: sysc_time_unit);
    pub fn sysc_start_delta();
    pub fn sysc_stop();
    pub fn sysc_pause();
    pub fn sysc_is_running() -> c_int;
    pub fn sysc_delta_count() -> u64;

    pub fn sysc_now(unit: sysc_time_unit) -> c_double;
    pub fn sysc_time_stamp_string() -> *mut c_char;
    pub fn sysc_string_free(value: *mut c_char);

    // ---------- 模块与进程 ----------
    pub fn sysc_module_new(name: *const c_char) -> *mut sysc_module;
    pub fn sysc_module_name(module: *const sysc_module) -> *const c_char;

    pub fn sysc_module_add_method(
        module: *mut sysc_module,
        name: *const c_char,
        function: sysc_fn,
        user: *mut c_void,
        dont_initialize: c_int,
        events: *const *const sysc_event,
        event_count: usize,
    );

    pub fn sysc_module_add_thread(
        module: *mut sysc_module,
        name: *const c_char,
        function: sysc_fn,
        user: *mut c_void,
        events: *const *const sysc_event,
        event_count: usize,
    );

    /// 只能在 `SC_THREAD` 回调内调用。
    pub fn sysc_wait_time(value: c_double, unit: sysc_time_unit);
    /// 只能在 `SC_THREAD` 回调内调用。
    pub fn sysc_wait_event(event: *const sysc_event);
    /// 只能在 `SC_THREAD` 回调内调用；返回事件是否被触发。
    pub fn sysc_wait_timeout(
        event: *const sysc_event,
        value: c_double,
        unit: sysc_time_unit,
    ) -> c_int;
    /// 只能在 `SC_THREAD` 回调内调用。
    pub fn sysc_wait_delta(cycles: c_int);

    // ---------- 信号 ----------
    pub fn sysc_signal_bool_new(name: *const c_char, initial: c_int) -> *mut sysc_signal;
    pub fn sysc_signal_bool_read(signal: *const sysc_signal) -> c_int;
    pub fn sysc_signal_bool_write(signal: *mut sysc_signal, value: c_int);

    pub fn sysc_signal_int32_new(name: *const c_char, initial: i32) -> *mut sysc_signal;
    pub fn sysc_signal_int32_read(signal: *const sysc_signal) -> i32;
    pub fn sysc_signal_int32_write(signal: *mut sysc_signal, value: i32);

    pub fn sysc_signal_uint32_new(name: *const c_char, initial: u32) -> *mut sysc_signal;
    pub fn sysc_signal_uint32_read(signal: *const sysc_signal) -> u32;
    pub fn sysc_signal_uint32_write(signal: *mut sysc_signal, value: u32);

    pub fn sysc_signal_int64_new(name: *const c_char, initial: i64) -> *mut sysc_signal;
    pub fn sysc_signal_int64_read(signal: *const sysc_signal) -> i64;
    pub fn sysc_signal_int64_write(signal: *mut sysc_signal, value: i64);

    pub fn sysc_signal_uint64_new(name: *const c_char, initial: u64) -> *mut sysc_signal;
    pub fn sysc_signal_uint64_read(signal: *const sysc_signal) -> u64;
    pub fn sysc_signal_uint64_write(signal: *mut sysc_signal, value: u64);

    pub fn sysc_signal_float_new(name: *const c_char, initial: c_float) -> *mut sysc_signal;
    pub fn sysc_signal_float_read(signal: *const sysc_signal) -> c_float;
    pub fn sysc_signal_float_write(signal: *mut sysc_signal, value: c_float);

    pub fn sysc_signal_double_new(name: *const c_char, initial: c_double) -> *mut sysc_signal;
    pub fn sysc_signal_double_read(signal: *const sysc_signal) -> c_double;
    pub fn sysc_signal_double_write(signal: *mut sysc_signal, value: c_double);

    pub fn sysc_signal_value_changed_event(signal: *const sysc_signal) -> *const sysc_event;
    /// 仅 `bool` 信号有边沿事件，其他类型返回空指针。
    pub fn sysc_signal_posedge_event(signal: *const sysc_signal) -> *const sysc_event;
    /// 仅 `bool` 信号有边沿事件，其他类型返回空指针。
    pub fn sysc_signal_negedge_event(signal: *const sysc_signal) -> *const sysc_event;

    // ---------- 时钟 ----------
    pub fn sysc_clock_new(
        name: *const c_char,
        period: c_double,
        period_unit: sysc_time_unit,
        duty_cycle: c_double,
        start: c_double,
        start_unit: sysc_time_unit,
        posedge_first: c_int,
    ) -> *mut sysc_clock;
    pub fn sysc_clock_read(clock: *const sysc_clock) -> c_int;
    pub fn sysc_clock_period_seconds(clock: *const sysc_clock) -> c_double;
    pub fn sysc_clock_posedge_event(clock: *const sysc_clock) -> *const sysc_event;
    pub fn sysc_clock_negedge_event(clock: *const sysc_clock) -> *const sysc_event;

    // ---------- 独立事件 ----------
    pub fn sysc_event_new(name: *const c_char) -> *mut sysc_event;
    pub fn sysc_event_name(event: *const sysc_event) -> *const c_char;
    pub fn sysc_event_notify(event: *mut sysc_event);
    pub fn sysc_event_notify_delayed(event: *mut sysc_event, value: c_double, unit: sysc_time_unit);
    pub fn sysc_event_cancel(event: *mut sysc_event);
    pub fn sysc_event_free(event: *mut sysc_event);

    // ---------- VCD 波形追踪 ----------
    pub fn sysc_trace_file_new(
        basename: *const c_char,
        unit: sysc_time_unit,
    ) -> *mut sysc_trace_file;
    pub fn sysc_trace_file_close(file: *mut sysc_trace_file);
    pub fn sysc_trace_signal(
        file: *mut sysc_trace_file,
        signal: *const sysc_signal,
        name: *const c_char,
    );
    pub fn sysc_trace_clock(
        file: *mut sysc_trace_file,
        clock: *const sysc_clock,
        name: *const c_char,
    );

    // ---------- TLM-2.0 负载 ----------
    pub fn sysc_tlm_payload_new() -> *mut sysc_tlm_payload;
    pub fn sysc_tlm_payload_free(payload: *mut sysc_tlm_payload);
    pub fn sysc_tlm_payload_reset(payload: *mut sysc_tlm_payload);
    pub fn sysc_tlm_payload_command(payload: *const sysc_tlm_payload) -> c_int;
    pub fn sysc_tlm_payload_set_command(payload: *mut sysc_tlm_payload, command: c_int);
    pub fn sysc_tlm_payload_address(payload: *const sysc_tlm_payload) -> u64;
    pub fn sysc_tlm_payload_set_address(payload: *mut sysc_tlm_payload, address: u64);
    pub fn sysc_tlm_payload_data(payload: *mut sysc_tlm_payload) -> *mut u8;
    pub fn sysc_tlm_payload_data_length(payload: *const sysc_tlm_payload) -> u32;
    pub fn sysc_tlm_payload_set_data(payload: *mut sysc_tlm_payload, data: *mut u8, length: u32);
    pub fn sysc_tlm_payload_streaming_width(payload: *const sysc_tlm_payload) -> u32;
    pub fn sysc_tlm_payload_set_streaming_width(payload: *mut sysc_tlm_payload, width: u32);
    pub fn sysc_tlm_payload_byte_enable(payload: *mut sysc_tlm_payload) -> *mut u8;
    pub fn sysc_tlm_payload_byte_enable_length(payload: *const sysc_tlm_payload) -> u32;
    pub fn sysc_tlm_payload_set_byte_enable(
        payload: *mut sysc_tlm_payload,
        enable: *mut u8,
        length: u32,
    );
    pub fn sysc_tlm_payload_response(payload: *const sysc_tlm_payload) -> c_int;
    pub fn sysc_tlm_payload_set_response(payload: *mut sysc_tlm_payload, response: c_int);
    pub fn sysc_tlm_payload_dmi_allowed(payload: *const sysc_tlm_payload) -> c_int;
    pub fn sysc_tlm_payload_set_dmi_allowed(payload: *mut sysc_tlm_payload, allowed: c_int);

    // ---------- TLM 自定义扩展 ----------
    pub fn sysc_tlm_payload_extension_set(
        payload: *mut sysc_tlm_payload,
        key: u32,
        value: *mut c_void,
        clone: sysc_tlm_extension_clone_fn,
        free: sysc_tlm_extension_free_fn,
    ) -> c_int;
    pub fn sysc_tlm_payload_extension_get(
        payload: *const sysc_tlm_payload,
        key: u32,
    ) -> *mut c_void;
    pub fn sysc_tlm_payload_extension_remove(payload: *mut sysc_tlm_payload, key: u32) -> c_int;

    // ---------- TLM-2.0 目标端 ----------
    pub fn sysc_tlm_target_new(name: *const c_char) -> *mut sysc_tlm_target;
    pub fn sysc_tlm_target_name(target: *const sysc_tlm_target) -> *const c_char;
    pub fn sysc_tlm_target_set_b_transport(
        target: *mut sysc_tlm_target,
        function: sysc_tlm_b_transport_fn,
        user: *mut c_void,
    );
    pub fn sysc_tlm_target_set_nb_transport_fw(
        target: *mut sysc_tlm_target,
        function: sysc_tlm_nb_transport_fn,
        user: *mut c_void,
    );
    pub fn sysc_tlm_target_set_get_dmi(
        target: *mut sysc_tlm_target,
        function: sysc_tlm_get_dmi_fn,
        user: *mut c_void,
    );
    pub fn sysc_tlm_target_set_transport_dbg(
        target: *mut sysc_tlm_target,
        function: sysc_tlm_transport_dbg_fn,
        user: *mut c_void,
    );

    // ---------- TLM-2.0 发起端 ----------
    pub fn sysc_tlm_initiator_new(name: *const c_char) -> *mut sysc_tlm_initiator;
    pub fn sysc_tlm_initiator_name(initiator: *const sysc_tlm_initiator) -> *const c_char;
    pub fn sysc_tlm_initiator_set_nb_transport_bw(
        initiator: *mut sysc_tlm_initiator,
        function: sysc_tlm_nb_transport_fn,
        user: *mut c_void,
    );
    pub fn sysc_tlm_initiator_set_invalidate_dmi(
        initiator: *mut sysc_tlm_initiator,
        function: sysc_tlm_invalidate_dmi_fn,
        user: *mut c_void,
    );

    // ---------- TLM-2.0 绑定与调用 ----------
    pub fn sysc_tlm_bind(initiator: *mut sysc_tlm_initiator, target: *mut sysc_tlm_target);
    pub fn sysc_tlm_initiator_b_transport(
        initiator: *mut sysc_tlm_initiator,
        payload: *mut sysc_tlm_payload,
        delay_s: *mut c_double,
    );
    pub fn sysc_tlm_initiator_nb_transport_fw(
        initiator: *mut sysc_tlm_initiator,
        payload: *mut sysc_tlm_payload,
        phase: *mut c_int,
        delay_s: *mut c_double,
    ) -> c_int;
    pub fn sysc_tlm_initiator_transport_dbg(
        initiator: *mut sysc_tlm_initiator,
        payload: *mut sysc_tlm_payload,
    ) -> u32;
    pub fn sysc_tlm_initiator_get_dmi(
        initiator: *mut sysc_tlm_initiator,
        payload: *mut sysc_tlm_payload,
        dmi: *mut sysc_tlm_dmi,
    ) -> c_int;

    // ---------- TLM 自定义协议 ----------
    pub fn sysc_tlm_custom_payload_new() -> *mut sysc_tlm_custom_payload;
    pub fn sysc_tlm_custom_payload_free(payload: *mut sysc_tlm_custom_payload);
    pub fn sysc_tlm_custom_payload_address(payload: *const sysc_tlm_custom_payload) -> u64;
    pub fn sysc_tlm_custom_payload_set_address(payload: *mut sysc_tlm_custom_payload, address: u64);
    pub fn sysc_tlm_custom_payload_data(payload: *mut sysc_tlm_custom_payload) -> *mut u8;
    pub fn sysc_tlm_custom_payload_data_length(payload: *const sysc_tlm_custom_payload) -> u32;
    pub fn sysc_tlm_custom_payload_set_data(
        payload: *mut sysc_tlm_custom_payload,
        data: *mut u8,
        length: u32,
    );
    pub fn sysc_tlm_custom_payload_metadata(payload: *const sysc_tlm_custom_payload) -> u64;
    pub fn sysc_tlm_custom_payload_set_metadata(
        payload: *mut sysc_tlm_custom_payload,
        metadata: u64,
    );
    pub fn sysc_tlm_custom_target_new(
        name: *const c_char,
        protocol_id: u32,
    ) -> *mut sysc_tlm_custom_target;
    pub fn sysc_tlm_custom_target_name(target: *const sysc_tlm_custom_target) -> *const c_char;
    pub fn sysc_tlm_custom_target_set_b_transport(
        target: *mut sysc_tlm_custom_target,
        function: sysc_tlm_custom_b_transport_fn,
        user: *mut c_void,
    );
    pub fn sysc_tlm_custom_target_set_nb_transport_fw(
        target: *mut sysc_tlm_custom_target,
        function: sysc_tlm_custom_nb_transport_fn,
        user: *mut c_void,
    );
    pub fn sysc_tlm_custom_initiator_new(
        name: *const c_char,
        protocol_id: u32,
    ) -> *mut sysc_tlm_custom_initiator;
    pub fn sysc_tlm_custom_initiator_name(
        initiator: *const sysc_tlm_custom_initiator,
    ) -> *const c_char;
    pub fn sysc_tlm_custom_initiator_set_nb_transport_bw(
        initiator: *mut sysc_tlm_custom_initiator,
        function: sysc_tlm_custom_nb_transport_fn,
        user: *mut c_void,
    );
    pub fn sysc_tlm_custom_bind(
        initiator: *mut sysc_tlm_custom_initiator,
        target: *mut sysc_tlm_custom_target,
    ) -> c_int;
    pub fn sysc_tlm_custom_initiator_b_transport(
        initiator: *mut sysc_tlm_custom_initiator,
        payload: *mut sysc_tlm_custom_payload,
        delay_s: *mut c_double,
    );
    pub fn sysc_tlm_custom_initiator_nb_transport_fw(
        initiator: *mut sysc_tlm_custom_initiator,
        payload: *mut sysc_tlm_custom_payload,
        phase: *mut u32,
        delay_s: *mut c_double,
    ) -> c_int;

    // ---------- 端口 ----------
    pub fn sysc_port_default_event(port: *const sysc_port) -> *const sysc_event;

    // ---------- FIFO ----------
    pub fn sysc_fifo_num_available(fifo: *const sysc_fifo) -> c_int;
    pub fn sysc_fifo_num_free(fifo: *const sysc_fifo) -> c_int;

    // ---------- 同步原语 ----------
    pub fn sysc_mutex_new(name: *const c_char) -> *mut sysc_mutex;
    pub fn sysc_mutex_lock(mutex: *mut sysc_mutex);
    pub fn sysc_mutex_unlock(mutex: *mut sysc_mutex);
    pub fn sysc_mutex_trylock(mutex: *mut sysc_mutex) -> c_int;

    pub fn sysc_semaphore_new(name: *const c_char, initial: c_int) -> *mut sysc_semaphore;
    pub fn sysc_semaphore_wait(semaphore: *mut sysc_semaphore);
    pub fn sysc_semaphore_post(semaphore: *mut sysc_semaphore);
    pub fn sysc_semaphore_trywait(semaphore: *mut sysc_semaphore) -> c_int;
    pub fn sysc_semaphore_get_value(semaphore: *const sysc_semaphore) -> c_int;

    // ---------- 事件组合 ----------
    pub fn sysc_wait_all(events: *const *const sysc_event, count: usize);
    pub fn sysc_wait_any(events: *const *const sysc_event, count: usize);
    pub fn sysc_wait_all_timeout(
        events: *const *const sysc_event,
        count: usize,
        value: c_double,
        unit: sysc_time_unit,
    ) -> c_int;
    pub fn sysc_wait_any_timeout(
        events: *const *const sysc_event,
        count: usize,
        value: c_double,
        unit: sysc_time_unit,
    ) -> c_int;

    // ---------- 进程句柄与动态进程 ----------
    pub fn sysc_current_process() -> *mut sysc_process;
    pub fn sysc_spawn_thread(
        name: *const c_char,
        function: sysc_fn,
        user: *mut c_void,
    ) -> *mut sysc_process;
    pub fn sysc_process_name(process: *const sysc_process) -> *const c_char;
    pub fn sysc_process_suspend(process: *mut sysc_process);
    pub fn sysc_process_resume(process: *mut sysc_process);
    pub fn sysc_process_kill(process: *mut sysc_process);
    pub fn sysc_process_reset(process: *mut sysc_process);

    // ---------- 层次结构 ----------
    pub fn sysc_top_level_count() -> usize;
    pub fn sysc_top_level_at(index: usize) -> *const sysc_object;
    pub fn sysc_find_object(name: *const c_char) -> *const sysc_object;
    pub fn sysc_object_name(object: *const sysc_object) -> *const c_char;
    pub fn sysc_object_basename(object: *const sysc_object) -> *const c_char;
    pub fn sysc_object_kind(object: *const sysc_object) -> *const c_char;
    pub fn sysc_object_child_count(object: *const sysc_object) -> usize;
    pub fn sysc_object_child(object: *const sysc_object, index: usize) -> *const sysc_object;

    // ---------- 报告 ----------
    pub fn sysc_report(severity: c_int, id: *const c_char, message: *const c_char);

    // ---------- TLM 时间解耦 ----------
    pub fn sysc_quantum_keeper_new() -> *mut sysc_quantum_keeper;
    pub fn sysc_quantum_keeper_set_global_quantum(
        keeper: *mut sysc_quantum_keeper,
        value: c_double,
        unit: sysc_time_unit,
    );
    pub fn sysc_quantum_keeper_reset(keeper: *mut sysc_quantum_keeper);
    pub fn sysc_quantum_keeper_inc(
        keeper: *mut sysc_quantum_keeper,
        value: c_double,
        unit: sysc_time_unit,
    );
    pub fn sysc_quantum_keeper_sync(keeper: *mut sysc_quantum_keeper);
    pub fn sysc_quantum_keeper_local_time(
        keeper: *const sysc_quantum_keeper,
        unit: sysc_time_unit,
    ) -> c_double;
    pub fn sysc_quantum_keeper_current_time(
        keeper: *const sysc_quantum_keeper,
        unit: sysc_time_unit,
    ) -> c_double;

    // ---------- TLM 负载生命周期 ----------
    pub fn sysc_tlm_payload_acquire(payload: *mut sysc_tlm_payload);
    pub fn sysc_tlm_payload_release(payload: *mut sysc_tlm_payload);
    pub fn sysc_tlm_payload_ref_count(payload: *const sysc_tlm_payload) -> c_int;

    // ---------- 与 C++ SystemC 模型按层次名互操作 ----------
    pub fn sysc_tlm_initiator_bind_external(
        initiator: *mut sysc_tlm_initiator,
        path: *const c_char,
    ) -> sysc_bind_status;
    pub fn sysc_tlm_target_bind_external(
        target: *mut sysc_tlm_target,
        path: *const c_char,
    ) -> sysc_bind_status;
    pub fn sysc_clock_bind_external_port(
        clock: *mut sysc_clock,
        path: *const c_char,
    ) -> sysc_bind_status;

    pub fn sysc_signal_bool_bind_external_port(
        signal: *mut sysc_signal,
        path: *const c_char,
    ) -> sysc_bind_status;
    pub fn sysc_signal_int32_bind_external_port(
        signal: *mut sysc_signal,
        path: *const c_char,
    ) -> sysc_bind_status;
    pub fn sysc_signal_uint32_bind_external_port(
        signal: *mut sysc_signal,
        path: *const c_char,
    ) -> sysc_bind_status;
    pub fn sysc_signal_int64_bind_external_port(
        signal: *mut sysc_signal,
        path: *const c_char,
    ) -> sysc_bind_status;
    pub fn sysc_signal_uint64_bind_external_port(
        signal: *mut sysc_signal,
        path: *const c_char,
    ) -> sysc_bind_status;
    pub fn sysc_signal_float_bind_external_port(
        signal: *mut sysc_signal,
        path: *const c_char,
    ) -> sysc_bind_status;
    pub fn sysc_signal_double_bind_external_port(
        signal: *mut sysc_signal,
        path: *const c_char,
    ) -> sysc_bind_status;

    pub fn sysc_port_bool_bind_external_signal(
        port: *mut sysc_port,
        path: *const c_char,
    ) -> sysc_bind_status;
    pub fn sysc_port_int32_bind_external_signal(
        port: *mut sysc_port,
        path: *const c_char,
    ) -> sysc_bind_status;
    pub fn sysc_port_uint32_bind_external_signal(
        port: *mut sysc_port,
        path: *const c_char,
    ) -> sysc_bind_status;
    pub fn sysc_port_int64_bind_external_signal(
        port: *mut sysc_port,
        path: *const c_char,
    ) -> sysc_bind_status;
    pub fn sysc_port_uint64_bind_external_signal(
        port: *mut sysc_port,
        path: *const c_char,
    ) -> sysc_bind_status;
    pub fn sysc_port_float_bind_external_signal(
        port: *mut sysc_port,
        path: *const c_char,
    ) -> sysc_bind_status;
    pub fn sysc_port_double_bind_external_signal(
        port: *mut sysc_port,
        path: *const c_char,
    ) -> sysc_bind_status;

}

/// 互操作绑定结果。
#[repr(C)]
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum sysc_bind_status {
    /// 绑定成功。
    SYSC_BIND_OK = 0,
    /// 层次名不存在（对象尚未创建或路径拼写错误）。
    SYSC_BIND_NOT_FOUND = 1,
    /// 对象存在，但不是可绑定的 SystemC 类型（端口方向/类型不匹配等）。
    SYSC_BIND_WRONG_KIND = 2,
}

/// 端口方向，与 `sc_in` / `sc_out` / `sc_inout` 对应。
#[repr(C)]
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum sysc_port_dir {
    SYSC_PORT_IN = 0,
    SYSC_PORT_OUT = 1,
    SYSC_PORT_INOUT = 2,
}

macro_rules! declare_port {
    ($ty:ty, $new:ident, $read:ident, $write:ident, $bind:ident) => {
        extern "C" {
            pub fn $new(name: *const c_char, dir: sysc_port_dir) -> *mut sysc_port;
            pub fn $read(port: *const sysc_port) -> $ty;
            pub fn $write(port: *mut sysc_port, value: $ty);
            pub fn $bind(port: *mut sysc_port, signal: *mut sysc_signal);
        }
    };
}

declare_port!(
    c_int,
    sysc_port_bool_new,
    sysc_port_bool_read,
    sysc_port_bool_write,
    sysc_port_bool_bind
);
declare_port!(
    i32,
    sysc_port_int32_new,
    sysc_port_int32_read,
    sysc_port_int32_write,
    sysc_port_int32_bind
);
declare_port!(
    u32,
    sysc_port_uint32_new,
    sysc_port_uint32_read,
    sysc_port_uint32_write,
    sysc_port_uint32_bind
);
declare_port!(
    i64,
    sysc_port_int64_new,
    sysc_port_int64_read,
    sysc_port_int64_write,
    sysc_port_int64_bind
);
declare_port!(
    u64,
    sysc_port_uint64_new,
    sysc_port_uint64_read,
    sysc_port_uint64_write,
    sysc_port_uint64_bind
);
declare_port!(
    f32,
    sysc_port_float_new,
    sysc_port_float_read,
    sysc_port_float_write,
    sysc_port_float_bind
);
declare_port!(
    f64,
    sysc_port_double_new,
    sysc_port_double_read,
    sysc_port_double_write,
    sysc_port_double_bind
);

macro_rules! declare_fifo {
    ($ty:ty, $new:ident, $read:ident, $write:ident, $nb_read:ident, $nb_write:ident, $peek:ident, $nb_peek:ident) => {
        extern "C" {
            pub fn $new(name: *const c_char, size: c_int) -> *mut sysc_fifo;
            pub fn $read(fifo: *mut sysc_fifo) -> $ty;
            pub fn $write(fifo: *mut sysc_fifo, value: $ty);
            pub fn $nb_read(fifo: *mut sysc_fifo, value: *mut $ty) -> c_int;
            pub fn $nb_write(fifo: *mut sysc_fifo, value: $ty) -> c_int;
            pub fn $peek(fifo: *mut sysc_fifo, value: *mut $ty) -> c_int;
            pub fn $nb_peek(fifo: *mut sysc_fifo, value: *mut $ty) -> c_int;
        }
    };
}

declare_fifo!(
    c_int,
    sysc_fifo_bool_new,
    sysc_fifo_bool_read,
    sysc_fifo_bool_write,
    sysc_fifo_bool_nb_read,
    sysc_fifo_bool_nb_write,
    sysc_fifo_bool_peek,
    sysc_fifo_bool_nb_peek
);
declare_fifo!(
    i32,
    sysc_fifo_int32_new,
    sysc_fifo_int32_read,
    sysc_fifo_int32_write,
    sysc_fifo_int32_nb_read,
    sysc_fifo_int32_nb_write,
    sysc_fifo_int32_peek,
    sysc_fifo_int32_nb_peek
);
declare_fifo!(
    u32,
    sysc_fifo_uint32_new,
    sysc_fifo_uint32_read,
    sysc_fifo_uint32_write,
    sysc_fifo_uint32_nb_read,
    sysc_fifo_uint32_nb_write,
    sysc_fifo_uint32_peek,
    sysc_fifo_uint32_nb_peek
);
declare_fifo!(
    i64,
    sysc_fifo_int64_new,
    sysc_fifo_int64_read,
    sysc_fifo_int64_write,
    sysc_fifo_int64_nb_read,
    sysc_fifo_int64_nb_write,
    sysc_fifo_int64_peek,
    sysc_fifo_int64_nb_peek
);
declare_fifo!(
    u64,
    sysc_fifo_uint64_new,
    sysc_fifo_uint64_read,
    sysc_fifo_uint64_write,
    sysc_fifo_uint64_nb_read,
    sysc_fifo_uint64_nb_write,
    sysc_fifo_uint64_peek,
    sysc_fifo_uint64_nb_peek
);
declare_fifo!(
    f32,
    sysc_fifo_float_new,
    sysc_fifo_float_read,
    sysc_fifo_float_write,
    sysc_fifo_float_nb_read,
    sysc_fifo_float_nb_write,
    sysc_fifo_float_peek,
    sysc_fifo_float_nb_peek
);
declare_fifo!(
    f64,
    sysc_fifo_double_new,
    sysc_fifo_double_read,
    sysc_fifo_double_write,
    sysc_fifo_double_nb_read,
    sysc_fifo_double_nb_write,
    sysc_fifo_double_peek,
    sysc_fifo_double_nb_peek
);

macro_rules! declare_analysis {
    ($ty:ty, $fn_ty:ident, $port_new:ident, $port_write:ident, $subscriber_new:ident, $bind:ident) => {
        pub type $fn_ty = Option<unsafe extern "C" fn(user: *mut c_void, value: $ty)>;
        extern "C" {
            pub fn $port_new(name: *const c_char) -> *mut sysc_analysis_port;
            pub fn $port_write(port: *mut sysc_analysis_port, value: $ty);
            pub fn $subscriber_new(
                function: $fn_ty,
                user: *mut c_void,
            ) -> *mut sysc_analysis_subscriber;
            pub fn $bind(port: *mut sysc_analysis_port, subscriber: *mut sysc_analysis_subscriber);
        }
    };
}

declare_analysis!(
    c_int,
    sysc_analysis_bool_fn,
    sysc_analysis_bool_port_new,
    sysc_analysis_bool_port_write,
    sysc_analysis_bool_subscriber_new,
    sysc_analysis_bool_bind
);
declare_analysis!(
    i32,
    sysc_analysis_int32_fn,
    sysc_analysis_int32_port_new,
    sysc_analysis_int32_port_write,
    sysc_analysis_int32_subscriber_new,
    sysc_analysis_int32_bind
);
declare_analysis!(
    u32,
    sysc_analysis_uint32_fn,
    sysc_analysis_uint32_port_new,
    sysc_analysis_uint32_port_write,
    sysc_analysis_uint32_subscriber_new,
    sysc_analysis_uint32_bind
);
declare_analysis!(
    i64,
    sysc_analysis_int64_fn,
    sysc_analysis_int64_port_new,
    sysc_analysis_int64_port_write,
    sysc_analysis_int64_subscriber_new,
    sysc_analysis_int64_bind
);
declare_analysis!(
    u64,
    sysc_analysis_uint64_fn,
    sysc_analysis_uint64_port_new,
    sysc_analysis_uint64_port_write,
    sysc_analysis_uint64_subscriber_new,
    sysc_analysis_uint64_bind
);
declare_analysis!(
    f32,
    sysc_analysis_float_fn,
    sysc_analysis_float_port_new,
    sysc_analysis_float_port_write,
    sysc_analysis_float_subscriber_new,
    sysc_analysis_float_bind
);
declare_analysis!(
    f64,
    sysc_analysis_double_fn,
    sysc_analysis_double_port_new,
    sysc_analysis_double_port_write,
    sysc_analysis_double_subscriber_new,
    sysc_analysis_double_bind
);

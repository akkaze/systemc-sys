/*
 * systemc-sys: 面向 Rust 的 SystemC C++ 接口层。
 *
 * SystemC 的模型库是纯 C++ 模板 API，无法被 bindgen 直接绑定，
 * 因此这里提供一层 extern "C" 的门面函数，把常用的内核对象
 * （模块、信号、时钟、事件、追踪文件）以及仿真控制函数暴露出来。
 * Rust 侧只依赖本头文件的 ABI，不依赖任何 C++ 符号。
 */
#ifndef SYSTEMC_SYS_SHIM_H
#define SYSTEMC_SYS_SHIM_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* 时间单位，与 sc_core::sc_time_unit 一一对应 */
typedef enum sysc_time_unit {
  SYSC_FS = 0,
  SYSC_PS = 1,
  SYSC_NS = 2,
  SYSC_US = 3,
  SYSC_MS = 4,
  SYSC_SEC = 5
} sysc_time_unit;

typedef struct sysc_module sysc_module;
typedef struct sysc_signal sysc_signal;
typedef struct sysc_clock sysc_clock;
typedef struct sysc_trace_file sysc_trace_file;

/* 进程回调：user 指向 Rust 侧的闭包指针 */
typedef void (*sysc_fn)(void *user);

#ifdef __cplusplus
namespace sc_core {
class sc_event;
}
typedef sc_core::sc_event sysc_event;
#else
typedef struct sysc_event sysc_event;
#endif

/* ---------- 版本 ---------- */

const char *sysc_version(void);

/* ---------- 时间与仿真控制 ---------- */

double sysc_time_resolution_seconds(void);
void sysc_set_time_resolution(double value, sysc_time_unit unit);

void sysc_start(double value, sysc_time_unit unit);
void sysc_start_delta(void);
void sysc_stop(void);
void sysc_pause(void);
int sysc_is_running(void);
uint64_t sysc_delta_count(void);

double sysc_now(sysc_time_unit unit);
char *sysc_time_stamp_string(void);
void sysc_string_free(char *s);

/* ---------- 模块与进程 ---------- */

sysc_module *sysc_module_new(const char *name);
const char *sysc_module_name(const sysc_module *module);
void sysc_module_add_method(sysc_module *module, const char *name, sysc_fn fn,
                            void *user, int dont_initialize,
                            const sysc_event *const *events,
                            size_t event_count);
void sysc_module_add_thread(sysc_module *module, const char *name, sysc_fn fn,
                            void *user, const sysc_event *const *events,
                            size_t event_count);

/* 以下 wait 函数只能在 SC_THREAD 回调内调用 */
void sysc_wait_time(double value, sysc_time_unit unit);
void sysc_wait_event(const sysc_event *event);
int sysc_wait_timeout(const sysc_event *event, double value,
                      sysc_time_unit unit);
void sysc_wait_delta(int cycles);

/* ---------- 信号（按值类型区分） ---------- */

sysc_signal *sysc_signal_bool_new(const char *name, int initial);
int sysc_signal_bool_read(const sysc_signal *signal);
void sysc_signal_bool_write(sysc_signal *signal, int value);

sysc_signal *sysc_signal_int32_new(const char *name, int32_t initial);
int32_t sysc_signal_int32_read(const sysc_signal *signal);
void sysc_signal_int32_write(sysc_signal *signal, int32_t value);

sysc_signal *sysc_signal_uint32_new(const char *name, uint32_t initial);
uint32_t sysc_signal_uint32_read(const sysc_signal *signal);
void sysc_signal_uint32_write(sysc_signal *signal, uint32_t value);

sysc_signal *sysc_signal_int64_new(const char *name, int64_t initial);
int64_t sysc_signal_int64_read(const sysc_signal *signal);
void sysc_signal_int64_write(sysc_signal *signal, int64_t value);

sysc_signal *sysc_signal_uint64_new(const char *name, uint64_t initial);
uint64_t sysc_signal_uint64_read(const sysc_signal *signal);
void sysc_signal_uint64_write(sysc_signal *signal, uint64_t value);

sysc_signal *sysc_signal_float_new(const char *name, float initial);
float sysc_signal_float_read(const sysc_signal *signal);
void sysc_signal_float_write(sysc_signal *signal, float value);

sysc_signal *sysc_signal_double_new(const char *name, double initial);
double sysc_signal_double_read(const sysc_signal *signal);
void sysc_signal_double_write(sysc_signal *signal, double value);

const sysc_event *sysc_signal_value_changed_event(const sysc_signal *signal);
/* 仅 bool 信号有边沿事件，其他类型返回 NULL */
const sysc_event *sysc_signal_posedge_event(const sysc_signal *signal);
const sysc_event *sysc_signal_negedge_event(const sysc_signal *signal);

/* ---------- 时钟 ---------- */

sysc_clock *sysc_clock_new(const char *name, double period,
                           sysc_time_unit period_unit, double duty_cycle,
                           double start, sysc_time_unit start_unit,
                           int posedge_first);
int sysc_clock_read(const sysc_clock *clock);
double sysc_clock_period_seconds(const sysc_clock *clock);
const sysc_event *sysc_clock_posedge_event(const sysc_clock *clock);
const sysc_event *sysc_clock_negedge_event(const sysc_clock *clock);

/* ---------- 独立事件 ---------- */

sysc_event *sysc_event_new(const char *name);
const char *sysc_event_name(const sysc_event *event);
void sysc_event_notify(sysc_event *event);
void sysc_event_notify_delayed(sysc_event *event, double value,
                               sysc_time_unit unit);
void sysc_event_cancel(sysc_event *event);
void sysc_event_free(sysc_event *event);

/* ---------- VCD 波形追踪 ---------- */

sysc_trace_file *sysc_trace_file_new(const char *basename, sysc_time_unit unit);
void sysc_trace_file_close(sysc_trace_file *file);
void sysc_trace_signal(sysc_trace_file *file, const sysc_signal *signal,
                       const char *name);
void sysc_trace_clock(sysc_trace_file *file, const sysc_clock *clock,
                      const char *name);

/* ---------- TLM-2.0 ---------- */

typedef struct sysc_tlm_payload sysc_tlm_payload;
typedef struct sysc_tlm_initiator sysc_tlm_initiator;
typedef struct sysc_tlm_target sysc_tlm_target;
typedef struct sysc_tlm_custom_payload sysc_tlm_custom_payload;
typedef struct sysc_tlm_custom_initiator sysc_tlm_custom_initiator;
typedef struct sysc_tlm_custom_target sysc_tlm_custom_target;

/* 数值与 tlm_command / tlm_response_status / tlm_phase / tlm_sync_enum 一致 */
typedef enum sysc_tlm_command {
  SYSC_TLM_READ = 0,
  SYSC_TLM_WRITE = 1,
  SYSC_TLM_IGNORE = 2
} sysc_tlm_command;

typedef enum sysc_tlm_response {
  SYSC_TLM_INCOMPLETE = 0,
  SYSC_TLM_OK = 1,
  SYSC_TLM_ADDRESS_ERROR = 2,
  SYSC_TLM_COMMAND_ERROR = 3,
  SYSC_TLM_BURST_ERROR = 4,
  SYSC_TLM_BYTE_ENABLE_ERROR = 5,
  SYSC_TLM_GENERIC_ERROR = 6
} sysc_tlm_response;

typedef enum sysc_tlm_phase {
  SYSC_TLM_UNINITIALIZED_PHASE = 0,
  SYSC_TLM_BEGIN_REQ = 1,
  SYSC_TLM_END_REQ = 2,
  SYSC_TLM_BEGIN_RESP = 3,
  SYSC_TLM_END_RESP = 4
} sysc_tlm_phase;

typedef enum sysc_tlm_sync {
  SYSC_TLM_ACCEPTED = 0,
  SYSC_TLM_UPDATED = 1,
  SYSC_TLM_COMPLETED = 2
} sysc_tlm_sync;

/* DMI 描述符的 C 镜像，时间单位为秒 */
typedef struct sysc_tlm_dmi {
  uint64_t start_address;
  uint64_t end_address;
  unsigned char *pointer;
  int read_allowed;
  int write_allowed;
  double read_latency_s;
  double write_latency_s;
} sysc_tlm_dmi;

/* 通用负载（tlm_generic_payload） */
sysc_tlm_payload *sysc_tlm_payload_new(void);
void sysc_tlm_payload_free(sysc_tlm_payload *payload);
void sysc_tlm_payload_reset(sysc_tlm_payload *payload);
int sysc_tlm_payload_command(const sysc_tlm_payload *payload);
void sysc_tlm_payload_set_command(sysc_tlm_payload *payload, int command);
uint64_t sysc_tlm_payload_address(const sysc_tlm_payload *payload);
void sysc_tlm_payload_set_address(sysc_tlm_payload *payload, uint64_t address);
unsigned char *sysc_tlm_payload_data(sysc_tlm_payload *payload);
unsigned int sysc_tlm_payload_data_length(const sysc_tlm_payload *payload);
void sysc_tlm_payload_set_data(sysc_tlm_payload *payload, unsigned char *data,
                               unsigned int length);
unsigned int sysc_tlm_payload_streaming_width(const sysc_tlm_payload *payload);
void sysc_tlm_payload_set_streaming_width(sysc_tlm_payload *payload,
                                          unsigned int width);
unsigned char *sysc_tlm_payload_byte_enable(sysc_tlm_payload *payload);
unsigned int
sysc_tlm_payload_byte_enable_length(const sysc_tlm_payload *payload);
void sysc_tlm_payload_set_byte_enable(sysc_tlm_payload *payload,
                                      unsigned char *enable,
                                      unsigned int length);
int sysc_tlm_payload_response(const sysc_tlm_payload *payload);
void sysc_tlm_payload_set_response(sysc_tlm_payload *payload, int response);
int sysc_tlm_payload_dmi_allowed(const sysc_tlm_payload *payload);
void sysc_tlm_payload_set_dmi_allowed(sysc_tlm_payload *payload, int allowed);

/* Rust 自定义扩展：key 由上层按类型分配。set 成功时 value 的所有权转交
 * 给负载，失败返回 0 且调用方保留所有权。原生 tlm_extension<T> 的 C++
 * 适配工具见 systemc_tlm_extension.hpp。 */
typedef void *(*sysc_tlm_extension_clone_fn)(const void *value);
typedef void (*sysc_tlm_extension_free_fn)(void *value);
int sysc_tlm_payload_extension_set(sysc_tlm_payload *payload, uint32_t key,
                                   void *value,
                                   sysc_tlm_extension_clone_fn clone,
                                   sysc_tlm_extension_free_fn free);
void *sysc_tlm_payload_extension_get(const sysc_tlm_payload *payload,
                                     uint32_t key);
int sysc_tlm_payload_extension_remove(sysc_tlm_payload *payload, uint32_t key);

/* 回调：延迟参数以秒为单位，可被调用方修改 */
typedef void (*sysc_tlm_b_transport_fn)(void *user, sysc_tlm_payload *payload,
                                        double *delay_s);
typedef int (*sysc_tlm_nb_transport_fn)(void *user, sysc_tlm_payload *payload,
                                        int *phase, double *delay_s);
typedef int (*sysc_tlm_get_dmi_fn)(void *user, sysc_tlm_payload *payload,
                                   sysc_tlm_dmi *dmi);
typedef unsigned int (*sysc_tlm_transport_dbg_fn)(void *user,
                                                  sysc_tlm_payload *payload);
typedef void (*sysc_tlm_invalidate_dmi_fn)(void *user, uint64_t start,
                                           uint64_t end);

/* 目标端（target socket，前向接口） */
sysc_tlm_target *sysc_tlm_target_new(const char *name);
const char *sysc_tlm_target_name(const sysc_tlm_target *target);
void sysc_tlm_target_set_b_transport(sysc_tlm_target *target,
                                     sysc_tlm_b_transport_fn function,
                                     void *user);
void sysc_tlm_target_set_nb_transport_fw(sysc_tlm_target *target,
                                         sysc_tlm_nb_transport_fn function,
                                         void *user);
void sysc_tlm_target_set_get_dmi(sysc_tlm_target *target,
                                 sysc_tlm_get_dmi_fn function, void *user);
void sysc_tlm_target_set_transport_dbg(sysc_tlm_target *target,
                                       sysc_tlm_transport_dbg_fn function,
                                       void *user);

/* 发起端（initiator socket，后向接口） */
sysc_tlm_initiator *sysc_tlm_initiator_new(const char *name);
const char *sysc_tlm_initiator_name(const sysc_tlm_initiator *initiator);
void sysc_tlm_initiator_set_nb_transport_bw(
    sysc_tlm_initiator *initiator, sysc_tlm_nb_transport_fn function,
    void *user);
void sysc_tlm_initiator_set_invalidate_dmi(
    sysc_tlm_initiator *initiator, sysc_tlm_invalidate_dmi_fn function,
    void *user);

/* 绑定与调用 */
void sysc_tlm_bind(sysc_tlm_initiator *initiator, sysc_tlm_target *target);
void sysc_tlm_initiator_b_transport(sysc_tlm_initiator *initiator,
                                    sysc_tlm_payload *payload,
                                    double *delay_s);
int sysc_tlm_initiator_nb_transport_fw(sysc_tlm_initiator *initiator,
                                      sysc_tlm_payload *payload, int *phase,
                                      double *delay_s);
unsigned int sysc_tlm_initiator_transport_dbg(sysc_tlm_initiator *initiator,
                                              sysc_tlm_payload *payload);
int sysc_tlm_initiator_get_dmi(sysc_tlm_initiator *initiator,
                               sysc_tlm_payload *payload, sysc_tlm_dmi *dmi);

/* ---------- TLM 自定义协议 ---------- */

/* 独立的 payload / unsigned int phase，不使用默认 GP 协议类型 */
sysc_tlm_custom_payload *sysc_tlm_custom_payload_new(void);
void sysc_tlm_custom_payload_free(sysc_tlm_custom_payload *payload);
uint64_t sysc_tlm_custom_payload_address(
    const sysc_tlm_custom_payload *payload);
void sysc_tlm_custom_payload_set_address(sysc_tlm_custom_payload *payload,
                                         uint64_t address);
unsigned char *sysc_tlm_custom_payload_data(sysc_tlm_custom_payload *payload);
unsigned int sysc_tlm_custom_payload_data_length(
    const sysc_tlm_custom_payload *payload);
void sysc_tlm_custom_payload_set_data(sysc_tlm_custom_payload *payload,
                                      unsigned char *data,
                                      unsigned int length);
uint64_t sysc_tlm_custom_payload_metadata(
    const sysc_tlm_custom_payload *payload);
void sysc_tlm_custom_payload_set_metadata(sysc_tlm_custom_payload *payload,
                                          uint64_t metadata);

typedef void (*sysc_tlm_custom_b_transport_fn)(
    void *user, sysc_tlm_custom_payload *payload, double *delay_s);
typedef int (*sysc_tlm_custom_nb_transport_fn)(
    void *user, sysc_tlm_custom_payload *payload, unsigned int *phase,
    double *delay_s);

sysc_tlm_custom_target *sysc_tlm_custom_target_new(const char *name,
                                                   uint32_t protocol_id);
const char *sysc_tlm_custom_target_name(
    const sysc_tlm_custom_target *target);
void sysc_tlm_custom_target_set_b_transport(
    sysc_tlm_custom_target *target, sysc_tlm_custom_b_transport_fn function,
    void *user);
void sysc_tlm_custom_target_set_nb_transport_fw(
    sysc_tlm_custom_target *target, sysc_tlm_custom_nb_transport_fn function,
    void *user);

sysc_tlm_custom_initiator *sysc_tlm_custom_initiator_new(
    const char *name, uint32_t protocol_id);
const char *sysc_tlm_custom_initiator_name(
    const sysc_tlm_custom_initiator *initiator);
void sysc_tlm_custom_initiator_set_nb_transport_bw(
    sysc_tlm_custom_initiator *initiator,
    sysc_tlm_custom_nb_transport_fn function, void *user);

int sysc_tlm_custom_bind(sysc_tlm_custom_initiator *initiator,
                         sysc_tlm_custom_target *target);
void sysc_tlm_custom_initiator_b_transport(
    sysc_tlm_custom_initiator *initiator, sysc_tlm_custom_payload *payload,
    double *delay_s);
int sysc_tlm_custom_initiator_nb_transport_fw(
    sysc_tlm_custom_initiator *initiator, sysc_tlm_custom_payload *payload,
    unsigned int *phase, double *delay_s);

/* ---------- 与 C++ SystemC 模型按层次名互操作 ---------- */

/* 绑定结果码 */
typedef enum sysc_bind_status {
  SYSC_BIND_OK = 0,
  SYSC_BIND_NOT_FOUND = 1,   /* 层次名不存在 */
  SYSC_BIND_WRONG_KIND = 2   /* 对象存在，但不是可绑定的 SystemC 类型 */
} sysc_bind_status;

/* 把 Rust 发起端绑定到 C++ 模块的目标套接字，path 形如 "cpp_mem.target" */
sysc_bind_status sysc_tlm_initiator_bind_external(sysc_tlm_initiator *initiator,
                                                   const char *path);
/* 把 C++ 模块的发起端套接字绑定到 Rust 目标端，path 形如 "cpp_cpu.initiator" */
sysc_bind_status sysc_tlm_target_bind_external(sysc_tlm_target *target,
                                               const char *path);

/* ---------- 端口（sc_in / sc_out / sc_inout） ---------- */

typedef struct sysc_port sysc_port;

typedef enum sysc_port_dir {
  SYSC_PORT_IN = 0,
  SYSC_PORT_OUT = 1,
  SYSC_PORT_INOUT = 2
} sysc_port_dir;

#define SYSC_DECLARE_PORT(SUFFIX, TYPE)                                       \
  sysc_port *sysc_port_##SUFFIX##_new(const char *name, sysc_port_dir dir);  \
  TYPE sysc_port_##SUFFIX##_read(const sysc_port *port);                     \
  void sysc_port_##SUFFIX##_write(sysc_port *port, TYPE value);              \
  void sysc_port_##SUFFIX##_bind(sysc_port *port, sysc_signal *signal)

SYSC_DECLARE_PORT(bool, int);
SYSC_DECLARE_PORT(int32, int32_t);
SYSC_DECLARE_PORT(uint32, uint32_t);
SYSC_DECLARE_PORT(int64, int64_t);
SYSC_DECLARE_PORT(uint64, uint64_t);
SYSC_DECLARE_PORT(float, float);
SYSC_DECLARE_PORT(double, double);
#undef SYSC_DECLARE_PORT

const sysc_event *sysc_port_default_event(const sysc_port *port);

/* 信号/端口与 C++ 模块互连：path 指向 C++ 模块的端口或信号对象 */
#define SYSC_DECLARE_EXTERNAL_BIND(SUFFIX)                                    \
  sysc_bind_status sysc_signal_##SUFFIX##_bind_external_port(                 \
      sysc_signal *signal, const char *path);                                 \
  sysc_bind_status sysc_port_##SUFFIX##_bind_external_signal(                 \
      sysc_port *port, const char *path)

SYSC_DECLARE_EXTERNAL_BIND(bool);
SYSC_DECLARE_EXTERNAL_BIND(int32);
SYSC_DECLARE_EXTERNAL_BIND(uint32);
SYSC_DECLARE_EXTERNAL_BIND(int64);
SYSC_DECLARE_EXTERNAL_BIND(uint64);
SYSC_DECLARE_EXTERNAL_BIND(float);
SYSC_DECLARE_EXTERNAL_BIND(double);
#undef SYSC_DECLARE_EXTERNAL_BIND

sysc_bind_status sysc_clock_bind_external_port(sysc_clock *clock,
                                               const char *path);

/* ---------- FIFO（sc_fifo / tlm_fifo 共用同一对象） ---------- */

typedef struct sysc_fifo sysc_fifo;

#define SYSC_DECLARE_FIFO(SUFFIX, TYPE)                                       \
  sysc_fifo *sysc_fifo_##SUFFIX##_new(const char *name, int size);           \
  TYPE sysc_fifo_##SUFFIX##_read(sysc_fifo *fifo);                           \
  void sysc_fifo_##SUFFIX##_write(sysc_fifo *fifo, TYPE value);              \
  int sysc_fifo_##SUFFIX##_nb_read(sysc_fifo *fifo, TYPE *value);            \
  int sysc_fifo_##SUFFIX##_nb_write(sysc_fifo *fifo, TYPE value);            \
  int sysc_fifo_##SUFFIX##_peek(sysc_fifo *fifo, TYPE *value);               \
  int sysc_fifo_##SUFFIX##_nb_peek(sysc_fifo *fifo, TYPE *value)

SYSC_DECLARE_FIFO(bool, int);
SYSC_DECLARE_FIFO(int32, int32_t);
SYSC_DECLARE_FIFO(uint32, uint32_t);
SYSC_DECLARE_FIFO(int64, int64_t);
SYSC_DECLARE_FIFO(uint64, uint64_t);
SYSC_DECLARE_FIFO(float, float);
SYSC_DECLARE_FIFO(double, double);
#undef SYSC_DECLARE_FIFO

int sysc_fifo_num_available(const sysc_fifo *fifo);
int sysc_fifo_num_free(const sysc_fifo *fifo);

/* ---------- 同步原语 ---------- */

typedef struct sysc_mutex sysc_mutex;
sysc_mutex *sysc_mutex_new(const char *name);
void sysc_mutex_lock(sysc_mutex *mutex);
void sysc_mutex_unlock(sysc_mutex *mutex);
int sysc_mutex_trylock(sysc_mutex *mutex);

typedef struct sysc_semaphore sysc_semaphore;
sysc_semaphore *sysc_semaphore_new(const char *name, int initial);
void sysc_semaphore_wait(sysc_semaphore *semaphore);
void sysc_semaphore_post(sysc_semaphore *semaphore);
int sysc_semaphore_trywait(sysc_semaphore *semaphore);
int sysc_semaphore_get_value(const sysc_semaphore *semaphore);

/* ---------- 事件组合（只能在 SC_THREAD 内等待） ---------- */

void sysc_wait_all(const sysc_event *const *events, size_t count);
void sysc_wait_any(const sysc_event *const *events, size_t count);
int sysc_wait_all_timeout(const sysc_event *const *events, size_t count,
                          double value, sysc_time_unit unit);
int sysc_wait_any_timeout(const sysc_event *const *events, size_t count,
                          double value, sysc_time_unit unit);

/* ---------- 进程句柄与动态进程 ---------- */

typedef struct sysc_process sysc_process;
sysc_process *sysc_current_process(void);
sysc_process *sysc_spawn_thread(const char *name, sysc_fn fn, void *user);
const char *sysc_process_name(const sysc_process *process);
void sysc_process_suspend(sysc_process *process);
void sysc_process_resume(sysc_process *process);
void sysc_process_kill(sysc_process *process);
void sysc_process_reset(sysc_process *process);

/* ---------- 层次结构 ---------- */

typedef struct sysc_object sysc_object;
size_t sysc_top_level_count(void);
const sysc_object *sysc_top_level_at(size_t index);
const sysc_object *sysc_find_object(const char *name);
const char *sysc_object_name(const sysc_object *object);
const char *sysc_object_basename(const sysc_object *object);
const char *sysc_object_kind(const sysc_object *object);
size_t sysc_object_child_count(const sysc_object *object);
const sysc_object *sysc_object_child(const sysc_object *object, size_t index);

/* ---------- 报告 ---------- */

/* severity: 0=info 1=warning 2=error 3=fatal */
void sysc_report(int severity, const char *id, const char *message);

/* ---------- TLM-1 analysis ---------- */

typedef struct sysc_analysis_port sysc_analysis_port;
typedef struct sysc_analysis_subscriber sysc_analysis_subscriber;

#define SYSC_DECLARE_ANALYSIS(SUFFIX, TYPE)                                   \
  typedef void (*sysc_analysis_##SUFFIX##_fn)(void *user, TYPE value);       \
  sysc_analysis_port *sysc_analysis_##SUFFIX##_port_new(const char *name);   \
  void sysc_analysis_##SUFFIX##_port_write(sysc_analysis_port *port,         \
                                           TYPE value);                      \
  sysc_analysis_subscriber *sysc_analysis_##SUFFIX##_subscriber_new(         \
      sysc_analysis_##SUFFIX##_fn fn, void *user);                           \
  void sysc_analysis_##SUFFIX##_bind(sysc_analysis_port *port,               \
                                     sysc_analysis_subscriber *subscriber)

SYSC_DECLARE_ANALYSIS(bool, int);
SYSC_DECLARE_ANALYSIS(int32, int32_t);
SYSC_DECLARE_ANALYSIS(uint32, uint32_t);
SYSC_DECLARE_ANALYSIS(int64, int64_t);
SYSC_DECLARE_ANALYSIS(uint64, uint64_t);
SYSC_DECLARE_ANALYSIS(float, float);
SYSC_DECLARE_ANALYSIS(double, double);
#undef SYSC_DECLARE_ANALYSIS

/* ---------- TLM 时间解耦 ---------- */

typedef struct sysc_quantum_keeper sysc_quantum_keeper;
sysc_quantum_keeper *sysc_quantum_keeper_new(void);
void sysc_quantum_keeper_set_global_quantum(sysc_quantum_keeper *keeper,
                                            double value,
                                            sysc_time_unit unit);
void sysc_quantum_keeper_reset(sysc_quantum_keeper *keeper);
void sysc_quantum_keeper_inc(sysc_quantum_keeper *keeper, double value,
                             sysc_time_unit unit);
void sysc_quantum_keeper_sync(sysc_quantum_keeper *keeper);
double sysc_quantum_keeper_local_time(const sysc_quantum_keeper *keeper,
                                      sysc_time_unit unit);
double sysc_quantum_keeper_current_time(const sysc_quantum_keeper *keeper,
                                        sysc_time_unit unit);

/* ---------- TLM 负载生命周期 ---------- */

void sysc_tlm_payload_acquire(sysc_tlm_payload *payload);
void sysc_tlm_payload_release(sysc_tlm_payload *payload);
int sysc_tlm_payload_ref_count(const sysc_tlm_payload *payload);

#ifdef __cplusplus
} /* extern "C" */
#endif

#endif /* SYSTEMC_SYS_SHIM_H */

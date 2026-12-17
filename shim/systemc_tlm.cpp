// systemc-sys: TLM-2.0 通用负载、socket 与时间解耦（quantum keeper）。

#include "systemc_shim_internal.h"

#include <systemc>
#include <tlm>
#include <tlm_utils/tlm_quantumkeeper.h>

using namespace sysc_shim;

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

tlm::tlm_generic_payload* as_gp(sysc_tlm_payload* payload) {
  return reinterpret_cast<tlm::tlm_generic_payload*>(payload);
}

const tlm::tlm_generic_payload* as_gp_const(const sysc_tlm_payload* payload) {
  return reinterpret_cast<const tlm::tlm_generic_payload*>(payload);
}

double time_in_unit(const sc_core::sc_time& time, sysc_time_unit unit) {
  return time.to_seconds() / unit_seconds(unit);
}

}  // namespace

struct sysc_quantum_keeper {
  tlm_utils::tlm_quantumkeeper keeper;
};

// ---------------------------------------------------------------------------
// socket 的传输接口实现
// ---------------------------------------------------------------------------

sysc_tlm_target::sysc_tlm_target(sc_core::sc_module_name name)
    : sc_core::sc_module(name), socket("socket") {
  socket.bind(*this);
}

void sysc_tlm_target::b_transport(tlm::tlm_generic_payload& txn,
                                  sc_core::sc_time& delay) {
  double seconds = delay.to_seconds();
  if (b_transport_fn != nullptr) {
    b_transport_fn(b_transport_user, reinterpret_cast<sysc_tlm_payload*>(&txn),
                   &seconds);
  }
  delay = sc_core::sc_time(seconds, sc_core::SC_SEC);
}

tlm::tlm_sync_enum sysc_tlm_target::nb_transport_fw(
    tlm::tlm_generic_payload& txn, tlm::tlm_phase& phase,
    sc_core::sc_time& delay) {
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

bool sysc_tlm_target::get_direct_mem_ptr(tlm::tlm_generic_payload& txn,
                                         tlm::tlm_dmi& dmi_data) {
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

unsigned int sysc_tlm_target::transport_dbg(tlm::tlm_generic_payload& txn) {
  if (dbg_fn == nullptr) {
    return 0;
  }
  return dbg_fn(dbg_user, reinterpret_cast<sysc_tlm_payload*>(&txn));
}

sysc_tlm_initiator::sysc_tlm_initiator(sc_core::sc_module_name name)
    : sc_core::sc_module(name), socket("socket") {
  socket.bind(*this);
}

tlm::tlm_sync_enum sysc_tlm_initiator::nb_transport_bw(
    tlm::tlm_generic_payload& txn, tlm::tlm_phase& phase,
    sc_core::sc_time& delay) {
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

void sysc_tlm_initiator::invalidate_direct_mem_ptr(sc_dt::uint64 start,
                                                   sc_dt::uint64 end) {
  if (invalidate_fn != nullptr) {
    invalidate_fn(invalidate_user, static_cast<uint64_t>(start),
                  static_cast<uint64_t>(end));
  }
}

extern "C" {

// ---------------------------------------------------------------------------
// 通用负载
// ---------------------------------------------------------------------------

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

// ---------------------------------------------------------------------------
// 目标端 / 发起端
// ---------------------------------------------------------------------------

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
// 时间解耦与负载生命周期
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

}  // extern "C"

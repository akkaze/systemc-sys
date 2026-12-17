// systemc-sys: 自定义 TLM 协议类型与 LT/AT socket。
//
// 这里使用独立的 payload 与 phase 类型实例化 TLM 接口，而不是给
// tlm_generic_payload 换一个名字。protocol_id 用于在 C ABI 边界拒绝
// 不同协议之间的误绑定。

#include "systemc_shim_internal.h"

struct sysc_tlm_custom_payload {
  uint64_t address = 0;
  unsigned char* data = nullptr;
  unsigned int data_length = 0;
  uint64_t metadata = 0;
};

namespace {

struct sysc_custom_protocol_types {
  using tlm_payload_type = sysc_tlm_custom_payload;
  using tlm_phase_type = unsigned int;
};

}  // namespace

struct sysc_tlm_custom_target
    : sc_core::sc_module,
      tlm::tlm_fw_transport_if<sysc_custom_protocol_types> {
  tlm::tlm_target_socket<32, sysc_custom_protocol_types> socket;
  uint32_t protocol_id;

  sysc_tlm_custom_b_transport_fn b_transport_fn = nullptr;
  void* b_transport_user = nullptr;
  sysc_tlm_custom_nb_transport_fn nb_fw_fn = nullptr;
  void* nb_fw_user = nullptr;

  sysc_tlm_custom_target(sc_core::sc_module_name name, uint32_t id)
      : sc_core::sc_module(name), socket("socket"), protocol_id(id) {
    socket.bind(*this);
  }

  void b_transport(sysc_tlm_custom_payload& payload,
                   sc_core::sc_time& delay) override {
    double seconds = delay.to_seconds();
    if (b_transport_fn != nullptr) {
      b_transport_fn(b_transport_user, &payload, &seconds);
    }
    delay = sc_core::sc_time(seconds, sc_core::SC_SEC);
  }

  tlm::tlm_sync_enum nb_transport_fw(sysc_tlm_custom_payload& payload,
                                     unsigned int& phase,
                                     sc_core::sc_time& delay) override {
    if (nb_fw_fn == nullptr) {
      return tlm::TLM_ACCEPTED;
    }
    double seconds = delay.to_seconds();
    int sync = nb_fw_fn(nb_fw_user, &payload, &phase, &seconds);
    delay = sc_core::sc_time(seconds, sc_core::SC_SEC);
    return static_cast<tlm::tlm_sync_enum>(sync);
  }

  bool get_direct_mem_ptr(sysc_tlm_custom_payload&, tlm::tlm_dmi&) override {
    return false;
  }

  unsigned int transport_dbg(sysc_tlm_custom_payload&) override { return 0; }
};

struct sysc_tlm_custom_initiator
    : sc_core::sc_module,
      tlm::tlm_bw_transport_if<sysc_custom_protocol_types> {
  tlm::tlm_initiator_socket<32, sysc_custom_protocol_types> socket;
  uint32_t protocol_id;

  sysc_tlm_custom_nb_transport_fn nb_bw_fn = nullptr;
  void* nb_bw_user = nullptr;

  sysc_tlm_custom_initiator(sc_core::sc_module_name name, uint32_t id)
      : sc_core::sc_module(name), socket("socket"), protocol_id(id) {
    socket.bind(*this);
  }

  tlm::tlm_sync_enum nb_transport_bw(sysc_tlm_custom_payload& payload,
                                     unsigned int& phase,
                                     sc_core::sc_time& delay) override {
    if (nb_bw_fn == nullptr) {
      return tlm::TLM_ACCEPTED;
    }
    double seconds = delay.to_seconds();
    int sync = nb_bw_fn(nb_bw_user, &payload, &phase, &seconds);
    delay = sc_core::sc_time(seconds, sc_core::SC_SEC);
    return static_cast<tlm::tlm_sync_enum>(sync);
  }

  void invalidate_direct_mem_ptr(sc_dt::uint64, sc_dt::uint64) override {}
};

extern "C" {

sysc_tlm_custom_payload* sysc_tlm_custom_payload_new(void) {
  return new sysc_tlm_custom_payload();
}

void sysc_tlm_custom_payload_free(sysc_tlm_custom_payload* payload) {
  delete payload;
}

uint64_t sysc_tlm_custom_payload_address(
    const sysc_tlm_custom_payload* payload) {
  return payload->address;
}

void sysc_tlm_custom_payload_set_address(sysc_tlm_custom_payload* payload,
                                         uint64_t address) {
  payload->address = address;
}

unsigned char* sysc_tlm_custom_payload_data(sysc_tlm_custom_payload* payload) {
  return payload->data;
}

unsigned int sysc_tlm_custom_payload_data_length(
    const sysc_tlm_custom_payload* payload) {
  return payload->data_length;
}

void sysc_tlm_custom_payload_set_data(sysc_tlm_custom_payload* payload,
                                      unsigned char* data,
                                      unsigned int length) {
  payload->data = data;
  payload->data_length = length;
}

uint64_t sysc_tlm_custom_payload_metadata(
    const sysc_tlm_custom_payload* payload) {
  return payload->metadata;
}

void sysc_tlm_custom_payload_set_metadata(sysc_tlm_custom_payload* payload,
                                          uint64_t metadata) {
  payload->metadata = metadata;
}

sysc_tlm_custom_target* sysc_tlm_custom_target_new(const char* name,
                                                   uint32_t protocol_id) {
  sc_core::sc_module_name module_name(sc_core::sc_gen_unique_name(name));
  return new sysc_tlm_custom_target(module_name, protocol_id);
}

const char* sysc_tlm_custom_target_name(
    const sysc_tlm_custom_target* target) {
  return target->name();
}

void sysc_tlm_custom_target_set_b_transport(
    sysc_tlm_custom_target* target, sysc_tlm_custom_b_transport_fn function,
    void* user) {
  target->b_transport_fn = function;
  target->b_transport_user = user;
}

void sysc_tlm_custom_target_set_nb_transport_fw(
    sysc_tlm_custom_target* target, sysc_tlm_custom_nb_transport_fn function,
    void* user) {
  target->nb_fw_fn = function;
  target->nb_fw_user = user;
}

sysc_tlm_custom_initiator* sysc_tlm_custom_initiator_new(
    const char* name, uint32_t protocol_id) {
  sc_core::sc_module_name module_name(sc_core::sc_gen_unique_name(name));
  return new sysc_tlm_custom_initiator(module_name, protocol_id);
}

const char* sysc_tlm_custom_initiator_name(
    const sysc_tlm_custom_initiator* initiator) {
  return initiator->name();
}

void sysc_tlm_custom_initiator_set_nb_transport_bw(
    sysc_tlm_custom_initiator* initiator,
    sysc_tlm_custom_nb_transport_fn function, void* user) {
  initiator->nb_bw_fn = function;
  initiator->nb_bw_user = user;
}

int sysc_tlm_custom_bind(sysc_tlm_custom_initiator* initiator,
                         sysc_tlm_custom_target* target) {
  if (initiator->protocol_id != target->protocol_id) {
    return 0;
  }
  initiator->socket.bind(target->socket);
  return 1;
}

void sysc_tlm_custom_initiator_b_transport(
    sysc_tlm_custom_initiator* initiator, sysc_tlm_custom_payload* payload,
    double* delay_s) {
  sc_core::sc_time delay(*delay_s, sc_core::SC_SEC);
  initiator->socket->b_transport(*payload, delay);
  *delay_s = delay.to_seconds();
}

int sysc_tlm_custom_initiator_nb_transport_fw(
    sysc_tlm_custom_initiator* initiator, sysc_tlm_custom_payload* payload,
    unsigned int* phase, double* delay_s) {
  sc_core::sc_time delay(*delay_s, sc_core::SC_SEC);
  tlm::tlm_sync_enum sync =
      initiator->socket->nb_transport_fw(*payload, *phase, delay);
  *delay_s = delay.to_seconds();
  return static_cast<int>(sync);
}

}  // extern "C"

// systemc-sys: 由 Rust 类型驱动的 TLM 通用负载扩展容器。
//
// SystemC 的扩展 ID 按 C++ 类型注册。Rust 类型无法直接实例化新的 C++
// tlm_extension<T>，因此用一个已注册的容器扩展保存多个 Rust 扩展值；
// 每个值由 Rust 的 TypeId 映射出的 key 区分，克隆与释放由回调完成。

#include "systemc_shim_internal.h"

#include <map>

namespace {

struct sysc_extension_entry {
  void* value;
  sysc_tlm_extension_clone_fn clone;
  sysc_tlm_extension_free_fn free;
};

class sysc_extension_container
    : public tlm::tlm_extension<sysc_extension_container> {
 public:
  sysc_extension_container() = default;

  sysc_extension_container(const sysc_extension_container&) = delete;
  sysc_extension_container& operator=(const sysc_extension_container&) = delete;

  ~sysc_extension_container() override { clear(); }

  tlm::tlm_extension_base* clone() const override {
    auto* result = new sysc_extension_container();
    result->copy_entries_from(*this);
    return result;
  }

  void copy_from(const tlm_extension_base& base) override {
    const auto& other = static_cast<const sysc_extension_container&>(base);
    clear();
    copy_entries_from(other);
  }

  void set(uint32_t key, sysc_extension_entry entry) {
    auto it = entries_.find(key);
    if (it != entries_.end()) {
      it->second.free(it->second.value);
      it->second = entry;
      return;
    }
    entries_.emplace(key, entry);
  }

  void* get(uint32_t key) const {
    auto it = entries_.find(key);
    return it == entries_.end() ? nullptr : it->second.value;
  }

  bool remove(uint32_t key) {
    auto it = entries_.find(key);
    if (it == entries_.end()) {
      return false;
    }
    it->second.free(it->second.value);
    entries_.erase(it);
    return true;
  }

 private:
  void clear() {
    for (auto& item : entries_) {
      item.second.free(item.second.value);
    }
    entries_.clear();
  }

  void copy_entries_from(const sysc_extension_container& other) {
    for (const auto& item : other.entries_) {
      void* value = item.second.clone(item.second.value);
      if (value != nullptr) {
        entries_.emplace(item.first,
                         sysc_extension_entry{value, item.second.clone,
                                              item.second.free});
      }
    }
  }

  std::map<uint32_t, sysc_extension_entry> entries_;
};

tlm::tlm_generic_payload* as_gp(sysc_tlm_payload* payload) {
  return reinterpret_cast<tlm::tlm_generic_payload*>(payload);
}

const tlm::tlm_generic_payload* as_gp_const(const sysc_tlm_payload* payload) {
  return reinterpret_cast<const tlm::tlm_generic_payload*>(payload);
}

sysc_extension_container* container_for_write(sysc_tlm_payload* payload) {
  auto* gp = as_gp(payload);
  // 对运行期较晚注册的其它 C++ 扩展也保持安全。
  gp->resize_extensions();
  auto* container = static_cast<sysc_extension_container*>(
      gp->get_extension(sysc_extension_container::ID));
  if (container == nullptr) {
    container = new sysc_extension_container();
    // 无 memory manager 时由 GP 析构释放；有 memory manager 时登记为
    // auto extension，让负载释放流程统一回收容器。
    if (gp->has_mm()) {
      gp->set_auto_extension(sysc_extension_container::ID, container);
    } else {
      gp->set_extension(sysc_extension_container::ID, container);
    }
  }
  return container;
}

const sysc_extension_container* container_for_read(
    const sysc_tlm_payload* payload) {
  auto* gp = const_cast<tlm::tlm_generic_payload*>(as_gp_const(payload));
  gp->resize_extensions();
  return static_cast<const sysc_extension_container*>(
      gp->get_extension(sysc_extension_container::ID));
}

}  // namespace

extern "C" {

int sysc_tlm_payload_extension_set(sysc_tlm_payload* payload, uint32_t key,
                                   void* value,
                                   sysc_tlm_extension_clone_fn clone,
                                   sysc_tlm_extension_free_fn free) {
  if (payload == nullptr || value == nullptr || clone == nullptr ||
      free == nullptr) {
    return 0;
  }
  container_for_write(payload)->set(
      key, sysc_extension_entry{value, clone, free});
  return 1;
}

void* sysc_tlm_payload_extension_get(const sysc_tlm_payload* payload,
                                     uint32_t key) {
  if (payload == nullptr) {
    return nullptr;
  }
  const auto* container = container_for_read(payload);
  return container == nullptr ? nullptr : container->get(key);
}

int sysc_tlm_payload_extension_remove(sysc_tlm_payload* payload, uint32_t key) {
  if (payload == nullptr) {
    return 0;
  }
  auto* container = container_for_write(payload);
  return container->remove(key) ? 1 : 0;
}

}  // extern "C"

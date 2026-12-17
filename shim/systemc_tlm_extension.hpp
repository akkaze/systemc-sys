/*
 * systemc-sys: 原生 C++ TLM 扩展适配工具。
 *
 * Rust 的 set_extension 使用按 key 索引的 shim 容器；本头文件服务另一条
 * 路径：在 C++ 适配层操作真正的 tlm_extension<T> 与 T::ID。模板只能在
 * 定义扩展类型的 C++ 编译单元中实例化，不能由 Rust TypeId 代替。
 */
#ifndef SYSTEMC_SYS_TLM_EXTENSION_HPP
#define SYSTEMC_SYS_TLM_EXTENSION_HPP

#include "systemc_shim.h"

#include <tlm>

#include <type_traits>

namespace sysc_shim {

inline tlm::tlm_generic_payload* as_generic_payload(
    sysc_tlm_payload* payload) {
  return reinterpret_cast<tlm::tlm_generic_payload*>(payload);
}

inline const tlm::tlm_generic_payload* as_generic_payload(
    const sysc_tlm_payload* payload) {
  return reinterpret_cast<const tlm::tlm_generic_payload*>(payload);
}

/* 读取原生扩展；同时兼容在负载构造后才注册的扩展类型。 */
template <typename T>
T* get_native_extension(const sysc_tlm_payload* payload) {
  static_assert(std::is_base_of<tlm::tlm_extension<T>, T>::value,
                "T 必须继承 tlm::tlm_extension<T>");
  if (payload == nullptr) {
    return nullptr;
  }
  auto* gp = const_cast<tlm::tlm_generic_payload*>(
      as_generic_payload(payload));
  gp->resize_extensions();
  return gp->get_extension<T>();
}

/*
 * 设置原生扩展并返回旧值，所有权规则与 tlm_generic_payload 一致。
 * 有 memory manager 时使用 set_auto_extension；否则调用方负责处理旧值。
 */
template <typename T>
T* set_native_extension(sysc_tlm_payload* payload, T* extension) {
  static_assert(std::is_base_of<tlm::tlm_extension<T>, T>::value,
                "T 必须继承 tlm::tlm_extension<T>");
  if (payload == nullptr || extension == nullptr) {
    return nullptr;
  }
  auto* gp = as_generic_payload(payload);
  gp->resize_extensions();
  if (gp->has_mm()) {
    return gp->set_auto_extension<T>(extension);
  }
  return gp->set_extension<T>(extension);
}

}  // namespace sysc_shim

#endif  // SYSTEMC_SYS_TLM_EXTENSION_HPP

// systemc-sys: 层次结构遍历与报告接口的 C 接口实现。

#include "systemc_shim_internal.h"

#include <systemc>

namespace {

const sc_core::sc_object* as_object(const sysc_object* object) {
  return reinterpret_cast<const sc_core::sc_object*>(object);
}

}  // namespace

extern "C" {

size_t sysc_top_level_count(void) {
  return sc_core::sc_get_top_level_objects().size();
}

const sysc_object* sysc_top_level_at(size_t index) {
  const auto& objects = sc_core::sc_get_top_level_objects();
  if (index >= objects.size()) {
    return nullptr;
  }
  return reinterpret_cast<const sysc_object*>(objects[index]);
}

const sysc_object* sysc_find_object(const char* name) {
  return reinterpret_cast<const sysc_object*>(sc_core::sc_find_object(name));
}

const char* sysc_object_name(const sysc_object* object) {
  return as_object(object)->name();
}

const char* sysc_object_basename(const sysc_object* object) {
  return as_object(object)->basename();
}

const char* sysc_object_kind(const sysc_object* object) {
  return as_object(object)->kind();
}

size_t sysc_object_child_count(const sysc_object* object) {
  return as_object(object)->get_child_objects().size();
}

const sysc_object* sysc_object_child(const sysc_object* object, size_t index) {
  const auto& children = as_object(object)->get_child_objects();
  if (index >= children.size()) {
    return nullptr;
  }
  return reinterpret_cast<const sysc_object*>(children[index]);
}

void sysc_report(int severity, const char* id, const char* message) {
  sc_core::sc_severity level = sc_core::SC_INFO;
  switch (severity) {
    case 1:
      level = sc_core::SC_WARNING;
      break;
    case 2:
      level = sc_core::SC_ERROR;
      break;
    case 3:
      level = sc_core::SC_FATAL;
      break;
    default:
      break;
  }
  sc_core::sc_report_handler::report(level, id, message, "rust", 0);
}

}  // extern "C"

// systemc-sys: FIFO（tlm_fifo）的 C 接口实现。

#include "systemc_shim_internal.h"

#include <tlm>

using namespace sysc_shim;

struct sysc_fifo {
  virtual ~sysc_fifo() = default;
  virtual int num_available() const = 0;
  virtual int num_free() const = 0;
};

template <typename T>
struct sysc_fifo_impl : sysc_fifo {
  tlm::tlm_fifo<T> fifo;

  sysc_fifo_impl(const char* name, int size) : fifo(name, size) {}

  int num_available() const override { return fifo.used(); }
  int num_free() const override {
    return fifo.size() < 0 ? -1 : fifo.size() - fifo.used();
  }
};

extern "C" {

#define SYSC_FIFO_IMPL(SUFFIX, TYPE)                                           \
  sysc_fifo* sysc_fifo_##SUFFIX##_new(const char* name, int size) {            \
    return new sysc_fifo_impl<TYPE>(name, size);                               \
  }                                                                            \
  TYPE sysc_fifo_##SUFFIX##_read(sysc_fifo* fifo) {                            \
    return static_cast<sysc_fifo_impl<TYPE>*>(fifo)->fifo.get();               \
  }                                                                            \
  void sysc_fifo_##SUFFIX##_write(sysc_fifo* fifo, TYPE value) {               \
    static_cast<sysc_fifo_impl<TYPE>*>(fifo)->fifo.put(value);                 \
  }                                                                            \
  int sysc_fifo_##SUFFIX##_nb_read(sysc_fifo* fifo, TYPE* value) {             \
    return static_cast<sysc_fifo_impl<TYPE>*>(fifo)->fifo.nb_get(*value) ? 1   \
                                                                          : 0; \
  }                                                                            \
  int sysc_fifo_##SUFFIX##_nb_write(sysc_fifo* fifo, TYPE value) {             \
    return static_cast<sysc_fifo_impl<TYPE>*>(fifo)->fifo.nb_put(value) ? 1    \
                                                                          : 0; \
  }                                                                            \
  int sysc_fifo_##SUFFIX##_peek(sysc_fifo* fifo, TYPE* value) {                \
    *value = static_cast<sysc_fifo_impl<TYPE>*>(fifo)->fifo.peek();            \
    return 1;                                                                  \
  }                                                                            \
  int sysc_fifo_##SUFFIX##_nb_peek(sysc_fifo* fifo, TYPE* value) {             \
    return static_cast<sysc_fifo_impl<TYPE>*>(fifo)->fifo.nb_peek(*value) ? 1  \
                                                                          : 0; \
  }

SYSC_FIFO_IMPL(int32, int32_t)
SYSC_FIFO_IMPL(uint32, uint32_t)
SYSC_FIFO_IMPL(int64, int64_t)
SYSC_FIFO_IMPL(uint64, uint64_t)
SYSC_FIFO_IMPL(float, float)
SYSC_FIFO_IMPL(double, double)
#undef SYSC_FIFO_IMPL

sysc_fifo* sysc_fifo_bool_new(const char* name, int size) {
  return new sysc_fifo_impl<bool>(name, size);
}

int sysc_fifo_bool_read(sysc_fifo* fifo) {
  return static_cast<sysc_fifo_impl<bool>*>(fifo)->fifo.get() ? 1 : 0;
}

void sysc_fifo_bool_write(sysc_fifo* fifo, int value) {
  static_cast<sysc_fifo_impl<bool>*>(fifo)->fifo.put(value != 0);
}

int sysc_fifo_bool_nb_read(sysc_fifo* fifo, int* value) {
  bool data = false;
  if (!static_cast<sysc_fifo_impl<bool>*>(fifo)->fifo.nb_get(data)) {
    return 0;
  }
  *value = data ? 1 : 0;
  return 1;
}

int sysc_fifo_bool_nb_write(sysc_fifo* fifo, int value) {
  return static_cast<sysc_fifo_impl<bool>*>(fifo)->fifo.nb_put(value != 0) ? 1
                                                                            : 0;
}

int sysc_fifo_bool_peek(sysc_fifo* fifo, int* value) {
  *value = static_cast<sysc_fifo_impl<bool>*>(fifo)->fifo.peek() ? 1 : 0;
  return 1;
}

int sysc_fifo_bool_nb_peek(sysc_fifo* fifo, int* value) {
  bool data = false;
  if (!static_cast<sysc_fifo_impl<bool>*>(fifo)->fifo.nb_peek(data)) {
    return 0;
  }
  *value = data ? 1 : 0;
  return 1;
}

int sysc_fifo_num_available(const sysc_fifo* fifo) {
  return fifo->num_available();
}

int sysc_fifo_num_free(const sysc_fifo* fifo) {
  return fifo->num_free();
}

}  // extern "C"

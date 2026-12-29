#pragma once
#include <esp_heap_caps.h>
#include <new>
#include <vector>

// Vectors in the external memory: kept pictures would fill the Core2's internal heap, which Bluetooth and WiFi need.
namespace bms::ui::retro {

template <class T>
struct PsramAllocator {
  using value_type = T;
  PsramAllocator() = default;
  template <class U>
  PsramAllocator(const PsramAllocator<U>&) {}
  T* allocate(size_t n) {
    void* p = heap_caps_malloc(n * sizeof(T), MALLOC_CAP_SPIRAM);
    if (!p) p = malloc(n * sizeof(T));
    if (!p) abort();
    return static_cast<T*>(p);
  }
  void deallocate(T* p, size_t) { free(p); }
  template <class U>
  bool operator==(const PsramAllocator<U>&) const { return true; }
  template <class U>
  bool operator!=(const PsramAllocator<U>&) const { return false; }
};

template <class T>
using PsramVector = std::vector<T, PsramAllocator<T>>;

}  // namespace bms::ui::retro

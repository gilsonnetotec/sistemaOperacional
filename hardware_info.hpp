#pragma once

#include <stdint.h>

namespace HardwareInfo {

struct CpuRegisters {
  uint32_t eax, ebx, ecx, edx;
};

inline CpuRegisters cpuid(uint32_t leaf) {
  CpuRegisters result;
  asm volatile("cpuid" : "=a"(result.eax), "=b"(result.ebx),
               "=c"(result.ecx), "=d"(result.edx) : "a"(leaf), "c"(0));
  return result;
}

inline void copy_register(char* text, uint32_t value) {
  for (unsigned int i = 0; i < 4; ++i) {
    text[i] = static_cast<char>(value >> (8 * i));
  }
}

inline uint32_t lower_memory_kib;
inline uint32_t upper_memory_kib;
inline bool memory_available;

inline void read_boot_memory(const void* multiboot_info, uint32_t magic) {
  constexpr uintptr_t mapped_limit = 4 * 1024 * 1024; // Initial map in loader.s.
  const uintptr_t address = reinterpret_cast<uintptr_t>(multiboot_info);
  if (magic != 0x2badb002 || address == 0 ||
      address > mapped_limit - 3 * sizeof(uint32_t) || address % alignof(uint32_t) != 0) {
    return;
  }

  // Multiboot 1 starts with flags, mem_lower and mem_upper, both sizes in KiB.
  const auto* fields = static_cast<const uint32_t*>(multiboot_info);
  if (fields[0] & 1) {
    lower_memory_kib = fields[1];
    upper_memory_kib = fields[2];
    memory_available = true;
  }
}

} // namespace HardwareInfo

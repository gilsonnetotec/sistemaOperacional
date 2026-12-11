#pragma once

#include "kernel.hpp"

// Primary IDE channel. The master is the system disk; the slave is read-only to the kernel.
class AtaDisk {
  static constexpr uint16_t data_port = 0x1F0;
  static constexpr uint16_t status_port = 0x1F7;
  static constexpr uint16_t control_port = 0x3F6;

  static uint8_t in8(uint16_t port) {
    uint8_t value;
    asm volatile("inb %1, %0" : "=a"(value) : "Nd"(port));
    return value;
  }

  static void out8(uint16_t port, uint8_t value) {
    asm volatile("outb %0, %1" : : "a"(value), "Nd"(port));
  }

  static void delay() {
    for (int i = 0; i < 4; ++i) {
      in8(control_port);
    }
  }

  static bool wait(bool data_ready, bool check_error = true) {
    // Give the host time to complete asynchronous writes and cache flushes.
    for (unsigned int i = 0; i < 5000000; ++i) {
      const uint8_t status = in8(status_port);
      if (status == 0 || status == 0xFF) {
        return false;
      }
      if (status & 0x80) {
        continue;
      }
      if (check_error && (status & 0x21)) {
        return false;
      }
      if (((status & 0x08) != 0) == data_ready &&
          (data_ready || (status & 0x40))) {
        return true;
      }
    }
    return false;
  }

  static bool start(uint64_t lba, uint8_t command, bool external = false) {
    const bool extended = lba > 0x0fffffffu;
    if (lba >= (1ull << 48) || (extended && command != 0x20)) {
      return false;
    }
    const uint8_t drive = external ? 0xF0 : 0xE0;
    out8(control_port, 0x02);
    out8(0x1F6, drive | (extended ? 0 : ((lba >> 24) & 0x0F)));
    delay();
    if (!wait(false, false)) {
      return false;
    }
    if (extended) {
      out8(0x1F2, 0);
      out8(0x1F3, lba >> 24);
      out8(0x1F4, lba >> 32);
      out8(0x1F5, lba >> 40);
    }
    out8(0x1F2, 1);
    out8(0x1F3, lba);
    out8(0x1F4, lba >> 8);
    out8(0x1F5, lba >> 16);
    out8(status_port, extended ? 0x24 : command);
    delay();
    return wait(true);
  }

public:
  static constexpr unsigned int sector_size = 512;

private:
  static bool read_sector(uint64_t lba, uint8_t* buffer, bool external) {
    if (!start(lba, 0x20, external)) {
      return false;
    }
    for (unsigned int i = 0; i < sector_size; i += 2) {
      uint16_t word;
      asm volatile("inw %1, %0" : "=a"(word) : "Nd"(data_port));
      buffer[i] = word;
      buffer[i + 1] = word >> 8;
    }
    delay();
    return wait(false);
  }

public:
  static bool read(uint32_t lba, uint8_t* buffer) {
    return read_sector(lba, buffer, false);
  }

  static bool read_external(uint64_t lba, uint8_t* buffer) {
    return read_sector(lba, buffer, true);
  }

  static bool write(uint32_t lba, const uint8_t* buffer) {
    if (!start(lba, 0x30)) {
      return false;
    }
    for (unsigned int i = 0; i < sector_size; i += 2) {
      const uint16_t word = buffer[i] | (buffer[i + 1] << 8);
      asm volatile("outw %0, %1" : : "a"(word), "Nd"(data_port));
    }
    delay();
    return wait(false);
  }

  static bool flush() {
    out8(status_port, 0xE7);
    delay();
    return wait(false);
  }
};

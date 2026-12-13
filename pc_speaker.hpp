#pragma once

#include <stdint.h>

namespace PcSpeaker {

inline uint8_t read_control() {
  uint8_t value;
  asm volatile("inb $0x61, %0" : "=a"(value));
  return value;
}

inline void write_port(uint16_t port, uint8_t value) {
  asm volatile("outb %0, %1" : : "a"(value), "Nd"(port));
}

inline void tone(unsigned int frequency, unsigned int milliseconds) {
  constexpr unsigned int pit_frequency = 1193182;
  constexpr uint8_t channel_output = 1 << 5;
  constexpr uint8_t speaker_enable = 3; // Channel 2 gate and speaker data.
  const unsigned int divisor = pit_frequency / frequency;
  const uint8_t control = read_control();

  write_port(0x61, control & ~speaker_enable);
  write_port(0x43, 0xb6); // Channel 2, low/high bytes, square wave.
  write_port(0x42, divisor & 0xff);
  write_port(0x42, divisor >> 8);
  write_port(0x61, control | speaker_enable);

  // Time the effect from channel 2 itself. Stop if the counter is unavailable.
  unsigned int edges = 2 * frequency * milliseconds / 1000;
  uint8_t previous = read_control() & channel_output;
  unsigned int polls = 0;
  while (edges != 0 && polls < 100000) {
    const uint8_t output = read_control() & channel_output;
    ++polls;
    if (output != previous) {
      previous = output;
      --edges;
      polls = 0;
    }
  }
  write_port(0x61, control & ~speaker_enable);
}

} // namespace PcSpeaker

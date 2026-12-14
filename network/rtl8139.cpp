#include "rtl8139.hpp"

namespace Network {
namespace {

constexpr uint16_t pci_address_port = 0x0cf8;
constexpr uint16_t pci_data_port = 0x0cfc;
constexpr uint16_t vendor_realtek = 0x10ec;
constexpr uint16_t device_rtl8139 = 0x8139;
constexpr size_t rx_ring_size = 8192;
constexpr size_t max_frame_size = 1536;
constexpr unsigned int tx_descriptor_count = 4;

uint16_t io_base;
FrameReceiver receive_frame;
uint8_t hardware_address[6];
alignas(256) volatile uint8_t rx_ring[rx_ring_size + max_frame_size + 16];
alignas(16) uint8_t tx_buffers[tx_descriptor_count][max_frame_size];
uint8_t rx_frame[max_frame_size];
bool tx_busy[tx_descriptor_count]{};
unsigned int rx_offset;
unsigned int tx_index;

uint8_t in8(uint16_t port) {
  uint8_t result;
  asm volatile("inb %1, %0" : "=a"(result) : "Nd"(port));
  return result;
}

uint32_t in32(uint16_t port) {
  uint32_t result;
  asm volatile("inl %1, %0" : "=a"(result) : "Nd"(port));
  return result;
}

void out8(uint16_t port, uint8_t value) {
  asm volatile("outb %0, %1" : : "a"(value), "Nd"(port));
}

void out16(uint16_t port, uint16_t value) {
  asm volatile("outw %0, %1" : : "a"(value), "Nd"(port));
}

void out32(uint16_t port, uint32_t value) {
  asm volatile("outl %0, %1" : : "a"(value), "Nd"(port));
}

uint32_t pci_read(unsigned int device, unsigned int function, uint8_t offset) {
  const uint32_t address = 0x80000000u | (device << 11) |
                           (function << 8) | (offset & 0xfcu);
  out32(pci_address_port, address);
  return in32(pci_data_port);
}

void pci_write(unsigned int device, unsigned int function, uint8_t offset,
               uint32_t value) {
  const uint32_t address = 0x80000000u | (device << 11) |
                           (function << 8) | (offset & 0xfcu);
  out32(pci_address_port, address);
  out32(pci_data_port, value);
}

bool find_device(unsigned int& device, unsigned int& function) {
  for (unsigned int slot = 0; slot < 32; ++slot) {
    const uint32_t id = pci_read(slot, 0, 0);
    if (id == 0xffffffffu ||
        static_cast<uint16_t>(id) != vendor_realtek ||
        static_cast<uint16_t>(id >> 16) != device_rtl8139) {
      continue;
    }
    device = slot;
    function = 0;
    return true;
  }
  return false;
}

uint32_t ring_u32(unsigned int offset) {
  return static_cast<uint32_t>(rx_ring[offset & (rx_ring_size - 1)]) |
         static_cast<uint32_t>(rx_ring[(offset + 1) & (rx_ring_size - 1)]) << 8 |
         static_cast<uint32_t>(rx_ring[(offset + 2) & (rx_ring_size - 1)]) << 16 |
         static_cast<uint32_t>(rx_ring[(offset + 3) & (rx_ring_size - 1)]) << 24;
}

void ring_copy(uint8_t* destination, unsigned int offset, size_t length) {
  for (size_t i = 0; i < length; ++i) {
    destination[i] =
        rx_ring[(offset + static_cast<unsigned int>(i)) & (rx_ring_size - 1)];
  }
}

void clear_rx_ring() {
  for (size_t i = 0; i < sizeof(rx_ring); ++i) {
    rx_ring[i] = 0;
  }
}

} // namespace

bool rtl8139_initialize(FrameReceiver receiver, uint8_t mac[6]) {
  unsigned int device = 0;
  unsigned int function = 0;
  if (!receiver || !mac || !find_device(device, function)) {
    return false;
  }

  const uint32_t bar0 = pci_read(device, function, 0x10);
  if ((bar0 & 1u) == 0 || (bar0 & 0xffffu) == 0) {
    return false;
  }
  io_base = static_cast<uint16_t>(bar0 & 0xfffcu);
  if (io_base > 0xff00u) {
    return false;
  }

  const uint32_t command = pci_read(device, function, 0x04);
  pci_write(device, function, 0x04, command | 0x00000005u);

  out8(io_base + 0x52, 0x00);
  out8(io_base + 0x37, 0x10);
  bool reset_complete = false;
  for (unsigned int retry = 0; retry < 1000000; ++retry) {
    if ((in8(io_base + 0x37) & 0x10) == 0) {
      reset_complete = true;
      break;
    }
  }
  if (!reset_complete) {
    io_base = 0;
    return false;
  }

  for (unsigned int i = 0; i < sizeof(hardware_address); ++i) {
    hardware_address[i] = in8(io_base + i);
    mac[i] = hardware_address[i];
  }
  if ((hardware_address[0] & 1u) != 0 ||
      (hardware_address[0] | hardware_address[1] | hardware_address[2] |
       hardware_address[3] | hardware_address[4] | hardware_address[5]) == 0) {
    io_base = 0;
    return false;
  }
  clear_rx_ring();
  for (bool& busy : tx_busy) {
    busy = false;
  }
  rx_offset = 0;
  tx_index = 0;
  receive_frame = receiver;

  out32(io_base + 0x30,
        static_cast<uint32_t>(reinterpret_cast<uintptr_t>(rx_ring)));
  out16(io_base + 0x38, 0xfff0);
  out16(io_base + 0x3c, 0);
  out16(io_base + 0x3e, 0xffff);
  out32(io_base + 0x40, 0x03000700);
  out32(io_base + 0x44, 0x0000008a);
  for (unsigned int i = 0; i < tx_descriptor_count; ++i) {
    out32(io_base + 0x20 + i * 4,
          static_cast<uint32_t>(reinterpret_cast<uintptr_t>(tx_buffers[i])));
  }
  out8(io_base + 0x37, 0x0c);
  return true;
}

void rtl8139_poll() {
  if (io_base == 0 || !receive_frame) {
    return;
  }

  unsigned int processed = 0;
  while (processed < 16 && (in8(io_base + 0x37) & 0x01) == 0) {
    const uint32_t header = ring_u32(rx_offset);
    const uint16_t status = static_cast<uint16_t>(header);
    const uint16_t received_length = static_cast<uint16_t>(header >> 16);
    const unsigned int packet_offset = rx_offset;

    if (received_length < 18 || received_length > max_frame_size + 4) {
      rx_offset = 0;
      out16(io_base + 0x38, 0xfff0);
      break;
    }

    const size_t frame_length = received_length - 4;
    if ((status & 0x0001u) != 0 && frame_length <= max_frame_size) {
      ring_copy(rx_frame, packet_offset + 4, frame_length);
      receive_frame(rx_frame, frame_length);
    }

    rx_offset = (rx_offset + received_length + 7u) & ~3u;
    rx_offset &= rx_ring_size - 1;
    out16(io_base + 0x38, static_cast<uint16_t>(rx_offset - 16));
    ++processed;
  }
}

bool rtl8139_transmit(const uint8_t* frame, size_t length) {
  if (io_base == 0 || !frame || length < 14 || length > max_frame_size) {
    return false;
  }

  const unsigned int slot = tx_index % tx_descriptor_count;
  if (tx_busy[slot]) {
    bool complete = false;
    for (unsigned int retry = 0; retry < 1000000; ++retry) {
      const uint32_t status = in32(io_base + 0x10 + slot * 4);
      if ((status & 0x4000c000u) != 0) {
        complete = true;
        break;
      }
    }
    if (!complete) {
      return false;
    }
  }

  size_t transmit_length = length < 60 ? 60 : length;
  for (size_t i = 0; i < length; ++i) {
    tx_buffers[slot][i] = frame[i];
  }
  for (size_t i = length; i < transmit_length; ++i) {
    tx_buffers[slot][i] = 0;
  }
  asm volatile("" : : : "memory");
  out32(io_base + 0x10 + slot * 4, static_cast<uint32_t>(transmit_length));
  tx_busy[slot] = true;
  ++tx_index;
  return true;
}

bool rtl8139_available() {
  return io_base != 0;
}

} // namespace Network

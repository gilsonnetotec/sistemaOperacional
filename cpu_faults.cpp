#include "cpu_faults.hpp"
#include "kernel.hpp"
#include "graphics.hpp"

extern "C" void (*const cpu_fault_stubs[32])();

namespace {
constexpr uint16_t code_selector = 0x08;
constexpr uint16_t tss_selector = 0x18;

struct [[gnu::packed]] TableRegister {
  uint16_t limit;
  uint64_t base;
};

struct [[gnu::packed]] Tss {
  uint32_t reserved0;
  uint64_t rsp[3];
  uint64_t reserved1;
  uint64_t ist[7];
  uint64_t reserved2;
  uint16_t reserved3;
  uint16_t io_bitmap;
};

struct [[gnu::packed]] Gate {
  uint16_t offset_low;
  uint16_t selector;
  uint8_t ist;
  uint8_t attributes;
  uint16_t offset_middle;
  uint32_t offset_high;
  uint32_t reserved;
};

static_assert(sizeof(Tss) == 104);
static_assert(sizeof(Gate) == 16);
alignas(16) Tss tss{};
alignas(16) Gate idt[32]{};
alignas(16) unsigned char double_fault_stack[16 * 1024];
alignas(16) uint64_t gdt[] = {0, 0x00af9b000000ffffull, 0x00cf93000000ffffull, 0, 0};

void print_hex(GJTecOS& terminal, uint64_t value) {
  terminal.printf("0x");
  for (int shift = 60; shift >= 0; shift -= 4) {
    terminal.put_char("0123456789ABCDEF"[(value >> shift) & 15]);
  }
}
} // namespace

void install_cpu_fault_handlers() {
  tss.ist[0] = reinterpret_cast<uint64_t>(double_fault_stack + sizeof(double_fault_stack));
  tss.io_bitmap = sizeof(Tss);
  const uint64_t address = reinterpret_cast<uint64_t>(&tss);
  gdt[3] = (sizeof(Tss) - 1) | ((address & 0xffffffu) << 16) |
           (0x89ull << 40) | (((address >> 24) & 0xffu) << 56);
  gdt[4] = address >> 32;

  for (unsigned int vector = 0; vector < 32; ++vector) {
    const auto offset = reinterpret_cast<uint64_t>(cpu_fault_stubs[vector]);
    idt[vector] = {static_cast<uint16_t>(offset), code_selector,
                   static_cast<uint8_t>(vector == 8 ? 1 : 0), 0x8e,
                   static_cast<uint16_t>(offset >> 16), static_cast<uint32_t>(offset >> 32), 0};
  }

  const TableRegister gdtr{sizeof(gdt) - 1, reinterpret_cast<uint64_t>(gdt)};
  const TableRegister idtr{sizeof(idt) - 1, reinterpret_cast<uint64_t>(idt)};
  asm volatile("lgdt %0; ltr %1; lidt %2" : :
               "m"(gdtr), "r"(tss_selector), "m"(idtr) : "memory");
}

extern "C" [[noreturn]] void cpu_fault(uint64_t vector, uint64_t error, uint64_t rip, uint64_t address) {
  Graphics::restore_text_on_fault();
  GJTecOS terminal;
  terminal.printf("GJ-TEC-OS: falha da CPU\nVetor: ");
  print_hex(terminal, vector);
  if (vector == 6) terminal.printf(" (instrucao invalida)");
  if (vector == 8) terminal.printf(" (falha dupla)");
  if (vector == 13) terminal.printf(" (protecao geral)");
  if (vector == 14) terminal.printf(" (falha de pagina)");
  terminal.printf("\nCodigo: ");
  print_hex(terminal, error);
  terminal.printf("\nRIP: ");
  print_hex(terminal, rip);
  if (vector == 14) {
    terminal.printf("\nEndereco: ");
    print_hex(terminal, address);
  }
  terminal.printf("\nKernel interrompido. Reinicie a maquina virtual.\n");
  for (;;) {
    asm volatile("cli; hlt");
  }
}

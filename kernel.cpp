#include "kernel.hpp"

GJTecOS::GJTecOS(){
  clear_screen();
}

void GJTecOS::clear_screen(){
  auto* video = reinterpret_cast<volatile uint16_t*>(VGA_MEMORY);
  for (int i = 0; i < VGA_WIDTH * VGA_HEIGHT; ++i) {
    video[i] = 0x0720;
  }
  cursor_x = cursor_y = 0;
}

void GJTecOS::advance_cursor(){
  cursor_x++;
  if (cursor_x >= VGA_WIDTH) {
    new_line();
  }
}

void GJTecOS::new_line(){
  cursor_x = 0;
  if (cursor_y < VGA_HEIGHT - 1) {
    ++cursor_y;
    return;
  }

  auto* video = reinterpret_cast<volatile uint16_t*>(VGA_MEMORY);
  const int last_row = VGA_WIDTH * (VGA_HEIGHT - 1);
  for (int i = 0; i < last_row; ++i) {
    video[i] = video[i + VGA_WIDTH];
  }
  for (int i = last_row; i < last_row + VGA_WIDTH; ++i) {
    video[i] = 0x0720;
  }
}

void GJTecOS::put_char(char c){
  auto* video = reinterpret_cast<volatile uint16_t*>(VGA_MEMORY);

  if (c == '\n') {
    new_line();
  } else if (c == '\b') {
    if (cursor_x > 0) {
      --cursor_x;
    } else if (cursor_y > 0) {
      --cursor_y;
      cursor_x = VGA_WIDTH - 1;
    }
    video[cursor_y * VGA_WIDTH + cursor_x] = 0x0720;
  } else {
    int index = cursor_y * VGA_WIDTH + cursor_x;
    video[index] = 0x0700 | static_cast<uint8_t>(c);
    advance_cursor();
  }
}

void GJTecOS::printf(const char* str){
  for (int i = 0; str[i] != '\0'; ++i) {
    put_char(str[i]);
  }
}

uint8_t GJTecOS::read_key_scancode(){
  uint8_t scancode = 0;
  while ((inb(KEYBOARD_STATUS_PORT) & 0x01) == 0);
  scancode = inb(KEYBOARD_DATA_PORT);
  return scancode;
}

void GJTecOS::read_line(char* line, unsigned int capacity){
  if (capacity == 0) {
    return;
  }

  // Scancodes PS/2 (set 1), indexados a partir da tecla 1.
  static constexpr char keys[] = "1234567890\0\0\0\0qwertyuiop\0\0\0\0"
                                 "asdfghjkl\0\0\0\0\0zxcvbnm,./";
  unsigned int length = 0;
  for (;;) {
    uint8_t code = read_key_scancode();
    if (code == 0xE0) {
      code = read_key_scancode();
      if (code != 0x1C) {
        continue;
      }
    } else if (code == 0xE1) {
      // Pause envia cinco bytes adicionais.
      for (int i = 0; i < 5; ++i) {
        read_key_scancode();
      }
      continue;
    }

    if (code == 0x01) {
      printf("\nReiniciando o sistema...\n");
      reboot_system();
    } else if (code == 0x1C) {
      line[length] = '\0';
      put_char('\n');
      return;
    } else if (code == 0x0E) {
      if (length > 0) {
        --length;
        put_char('\b');
      }
    } else if (length < capacity - 1) {
      char key = '\0';
      if (code >= 0x02 && code - 0x02 < static_cast<int>(sizeof(keys) - 1)) {
        key = keys[code - 0x02];
      } else if (code == 0x39) {
        key = ' ';
      }
      if (key != '\0') {
        line[length++] = key;
        put_char(key);
      }
    }
  }
}

void GJTecOS::reboot_system(){
  while ((inb(KEYBOARD_STATUS_PORT) & 0x02) != 0);
  outb(KEYBOARD_STATUS_PORT, 0xFE);
}

[[noreturn]] void GJTecOS::shutdown_system(){
  // Na maquina PC padrao do QEMU, PM1a_CNT em 0x604 usa SLP_TYP=0 para S5.
  const uint16_t pm1_control = 0x604;
  const uint16_t sleep_enable = 1u << 13;
  asm volatile("outw %0, %1" : : "a"(sleep_enable), "Nd"(pm1_control));
  for (;;) {
    asm volatile("cli; hlt");
  }
}

inline uint8_t GJTecOS::inb(uint16_t port){
  uint8_t result;
  asm volatile("inb %1, %0" : "=a"(result) : "Nd"(port));
  return result;
}
inline void GJTecOS::outb(uint16_t port, uint8_t value){
  asm volatile("outb %0, %1" : : "a"(value), "Nd"(port));
}

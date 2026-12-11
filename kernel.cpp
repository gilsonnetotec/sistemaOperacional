#include "kernel.hpp"

GJTecOS::GJTecOS(){
  clear_screen();
  cursor_x = cursor_y = 0;
}

void GJTecOS::clear_screen(){
  unsigned short* VideoMemory = reinterpret_cast<unsigned short*>(VGA_MEMORY);
  for (int i = 0; i < VGA_WIDTH * VGA_HEIGHT; ++i) {
    VideoMemory[i] = (VideoMemory[i] & 0xFF00) | ' ';
  }
}

void GJTecOS::move_cursor(int x, int y){
  cursor_x = x;
  cursor_y = y;
}

void GJTecOS::advance_cursor(){
  cursor_x++;
  if (cursor_x >= VGA_WIDTH) {
    cursor_x = 0;
    cursor_y++;
  }
  if (cursor_y >= VGA_HEIGHT) {
    cursor_y = VGA_HEIGHT - 1;
  }
}

void GJTecOS::put_char(char c){
  unsigned short* VideoMemory = reinterpret_cast<unsigned short*>(VGA_MEMORY);

  if (c == '\n') {
    cursor_x = 0;
    cursor_y++;
    if (cursor_y >= VGA_HEIGHT) {
      cursor_y = VGA_HEIGHT - 1;
    }
  } else {
    int index = cursor_y * VGA_WIDTH + cursor_x;
    VideoMemory[index] = (VideoMemory[index] & 0xFF00) | c;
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

void GJTecOS::reboot_system(){
  outb(KEYBOARD_STATUS_PORT, 0xFE);
}

inline uint8_t GJTecOS::inb(uint16_t port){
  uint8_t result;
  asm volatile("inb %1, %0" : "=a"(result) : "Nd"(port));
  return result;
}
inline void GJTecOS::outb(uint16_t port, uint8_t value){
  asm volatile("outb %0, %1" : : "a"(value), "Nd"(port));
}

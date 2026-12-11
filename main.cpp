#include "kernel.hpp"

extern "C" void kmain(void* multiboot_structure, unsigned int magicnumber){

  GJTecOS terminal;

  terminal.printf("GJ OS SISTEMA\n");
  terminal.printf("Aperte ESC para reiniciar o sistema\n");

  while (1){
    uint8_t scancode = terminal.read_key_scancode();
     if (scancode == terminal.ESC_SCANCODE) {
      terminal.printf("\nReiniciando o sistema...\n");
      terminal.reboot_system(); // Reiniciar o sistema
   /**
    *  if (scancode == terminal.ENTER_SCANCODE) {
      terminal.printf("\nReiniciando o sistema...\n");
      terminal.reboot_system(); // Reiniciar o sistema
    }
    */
     }
  }
}


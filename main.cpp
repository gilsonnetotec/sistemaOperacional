#include "kernel.hpp"

namespace {

bool equals(const char* text, const char* command) {
  while (*text == *command && *text != '\0') {
    ++text;
    ++command;
  }
  return *text == *command;
}

bool is_number(const char* text) {
  for (; *text != '\0'; ++text) {
    if (*text < '0' || *text > '9') {
      return false;
    }
  }
  return true;
}

} // namespace

extern "C" void kmain(void*, unsigned int) {
  GJTecOS terminal;
  char line[64];

  terminal.printf("GJ OS SISTEMA\n");
  terminal.printf("Digite ajuda para listar os comandos ou ESC para reiniciar.\n");

  for (;;) {
    terminal.printf("> ");
    terminal.read_line(line, sizeof(line));

    char* input = line;
    while (*input == ' ') {
      ++input;
    }
    char* end = input;
    for (char* current = input; *current != '\0'; ++current) {
      if (*current != ' ') {
        end = current + 1;
      }
    }
    *end = '\0';

    if (*input == '\0') {
      continue;
    }
    if (equals(input, "ajuda")) {
      terminal.printf("ajuda     Lista os comandos\n");
      terminal.printf("limpar    Limpa a tela\n");
      terminal.printf("reiniciar Reinicia o sistema\n");
      terminal.printf("Digite um numero para exibi-lo.\n");
    } else if (equals(input, "limpar")) {
      terminal.clear_screen();
    } else if (equals(input, "reiniciar")) {
      terminal.printf("Reiniciando o sistema...\n");
      terminal.reboot_system();
    } else if (is_number(input)) {
      terminal.printf("Numero recebido: ");
      terminal.printf(input);
      terminal.printf("\n");
    } else {
      terminal.printf("Comando desconhecido. Digite ajuda.\n");
    }
  }
}

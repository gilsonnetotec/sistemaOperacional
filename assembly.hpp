#pragma once

#include "bytecode.hpp"

class AssemblyProgram {
  enum class Op { mov, add, sub, cmp, jmp, jz, jnz, call, ret };
  enum class Service { imprimir_numero, imprimir_caractere, nova_linha };

  struct Instruction {
    Op op;
    int destination;
    int source_register;
    uint32_t immediate;
    const char* label;
    unsigned int line;
  };
  struct Label {
    const char* name;
    unsigned int target;
  };

  static constexpr unsigned int instruction_limit = 96;
  static constexpr unsigned int label_limit = 32;
  static constexpr unsigned int step_limit = 4096;

  GJTecOS& terminal;
  Instruction instructions[instruction_limit];
  Label labels[label_limit];
  unsigned int instruction_count = 0;
  unsigned int label_count = 0;

  static bool equal(const char* left, const char* right) {
    while (*left != '\0' && *left == *right) {
      ++left;
      ++right;
    }
    return *left == *right;
  }

  static char* split(char* text, char separator) {
    while (*text != '\0' && *text != separator) {
      ++text;
    }
    if (*text == '\0') {
      return nullptr;
    }
    *text = '\0';
    return text + 1;
  }

  static char* trim(char* text) {
    while (*text == ' ' || *text == '\t') {
      ++text;
    }
    char* end = text;
    for (char* cursor = text; *cursor != '\0'; ++cursor) {
      if (*cursor == '\t') {
        *cursor = ' ';
      }
      if (*cursor != ' ') {
        end = cursor + 1;
      }
    }
    *end = '\0';
    return text;
  }

  static bool name_character(char value, bool allow_digits) {
    return (value >= 'a' && value <= 'z') || value == '_' ||
           (allow_digits && value >= '0' && value <= '9');
  }

  static bool valid_label(const char* name) {
    if (!name_character(*name, false)) {
      return false;
    }
    while (*++name != '\0') {
      if (!name_character(*name, true)) {
        return false;
      }
    }
    return true;
  }

  int label_target(const char* name) const {
    for (unsigned int i = 0; i < label_count; ++i) {
      if (equal(labels[i].name, name)) {
        return labels[i].target;
      }
    }
    return -1;
  }

  static int register_index(const char* name) {
    static constexpr const char* names[] = {"eax", "ebx", "ecx", "edx"};
    for (int i = 0; i < 4; ++i) {
      if (equal(name, names[i])) {
        return i;
      }
    }
    return -1;
  }

  static bool number(const char* text, uint32_t& value) {
    uint32_t base = 10;
    if (text[0] == '0' && text[1] == 'x') {
      base = 16;
      text += 2;
    }
    if (*text == '\0') {
      return false;
    }
    value = 0;
    for (; *text != '\0'; ++text) {
      uint32_t digit = 16;
      if (*text >= '0' && *text <= '9') {
        digit = *text - '0';
      } else if (*text >= 'a' && *text <= 'f') {
        digit = *text - 'a' + 10;
      }
      if (digit >= base || value > (0xffffffffu - digit) / base) {
        return false;
      }
      value = value * base + digit;
    }
    return true;
  }

  const char* assemble_line(char* line, unsigned int line_number) {
    split(line, ';');
    line = trim(line);
    if (char* rest = split(line, ':')) {
      line = trim(line);
      if (!valid_label(line) || label_count == label_limit || label_target(line) >= 0) {
        return "Rotulo invalido, duplicado ou limite de rotulos atingido.";
      }
      labels[label_count++] = {line, instruction_count};
      line = trim(rest);
    }
    if (*line == '\0') {
      return "";
    }
    if (instruction_count == instruction_limit) {
      return "Limite de instrucoes atingido.";
    }

    char* arguments = split(line, ' ');
    arguments = arguments ? trim(arguments) : line + length(line);
    static constexpr const char* mnemonics[] = {
      "mov", "add", "sub", "cmp", "jmp", "jz", "jnz", "call", "ret"
    };
    unsigned int opcode = 0;
    while (opcode < sizeof(mnemonics) / sizeof(mnemonics[0]) &&
           !equal(line, mnemonics[opcode])) {
      ++opcode;
    }
    if (opcode == sizeof(mnemonics) / sizeof(mnemonics[0])) {
      return "Instrucao desconhecida.";
    }

    Instruction instruction{static_cast<Op>(opcode), 0, -1, 0, nullptr, line_number};
    switch (instruction.op) {
      case Op::mov:
      case Op::add:
      case Op::sub:
      case Op::cmp: {
        char* source = split(arguments, ',');
        if (!source) {
          return "Use registrador, operando.";
        }
        instruction.destination = register_index(trim(arguments));
        source = trim(source);
        instruction.source_register = register_index(source);
        if (instruction.destination < 0 ||
            (instruction.source_register < 0 && !number(source, instruction.immediate))) {
          return "Operando invalido.";
        }
        break;
      }
      case Op::jmp:
      case Op::jz:
      case Op::jnz:
        if (!valid_label(arguments)) {
          return "Rotulo de destino invalido.";
        }
        instruction.label = arguments;
        break;
      case Op::call:
        if (equal(arguments, "imprimir_numero")) {
          instruction.immediate = static_cast<uint32_t>(Service::imprimir_numero);
        } else if (equal(arguments, "imprimir_caractere")) {
          instruction.immediate = static_cast<uint32_t>(Service::imprimir_caractere);
        } else if (equal(arguments, "nova_linha")) {
          instruction.immediate = static_cast<uint32_t>(Service::nova_linha);
        } else {
          return "Rotina desconhecida. Consulte asmlib.";
        }
        break;
      case Op::ret:
        if (*arguments != '\0') {
          return "ret recebe zero operandos.";
        }
        break;
    }
    instructions[instruction_count++] = instruction;
    return "";
  }

  static unsigned int length(const char* text) {
    unsigned int size = 0;
    while (text[size] != '\0') {
      ++size;
    }
    return size;
  }

  void print_number(uint32_t value) {
    char digits[10];
    unsigned int count = 0;
    do {
      digits[count++] = '0' + value % 10;
      value /= 10;
    } while (value != 0);
    while (count > 0) {
      terminal.put_char(digits[--count]);
    }
  }

  void report_error(unsigned int line, const char* error) {
    terminal.printf("Assembly, linha ");
    print_number(line);
    terminal.printf(": ");
    terminal.printf(error);
    terminal.printf("\n");
  }

  void execute() {
    uint32_t registers[4]{};
    bool zero = false;
    unsigned int pc = 0;
    for (unsigned int step = 0; step < step_limit && pc < instruction_count; ++step) {
      const Instruction& instruction = instructions[pc++];
      uint32_t& destination = registers[instruction.destination];
      const uint32_t value = instruction.source_register >= 0
          ? registers[instruction.source_register] : instruction.immediate;

      switch (instruction.op) {
        case Op::mov: destination = value; break;
        case Op::add: destination += value; zero = destination == 0; break;
        case Op::sub: destination -= value; zero = destination == 0; break;
        case Op::cmp: zero = destination == value; break;
        case Op::jmp: pc = value; break;
        case Op::jz: if (zero) pc = value; break;
        case Op::jnz: if (!zero) pc = value; break;
        case Op::call:
          switch (static_cast<Service>(value)) {
            case Service::imprimir_numero: print_number(registers[0]); break;
            case Service::imprimir_caractere:
              if (registers[0] >= ' ' && registers[0] <= '~') {
                terminal.put_char(static_cast<char>(registers[0]));
              }
              break;
            case Service::nova_linha: terminal.put_char('\n'); break;
          }
          break;
        case Op::ret: return;
      }
    }
    if (pc < instruction_count) {
      terminal.printf("\nAssembly: limite de passos atingido.\n");
    }
  }

  bool assemble(char* source) {
    unsigned int line_number = 0;
    while (source) {
      char* next = split(source, '\n');
      const char* error = assemble_line(source, ++line_number);
      if (*error != '\0') {
        report_error(line_number, error);
        return false;
      }
      source = next;
    }
    if (instruction_count == 0) {
      terminal.printf("Arquivo sem instrucoes. Use editar para programar.\n");
      return false;
    }
    for (unsigned int i = 0; i < instruction_count; ++i) {
      Instruction& instruction = instructions[i];
      if (instruction.label) {
        const int target = label_target(instruction.label);
        if (target < 0) {
          report_error(instruction.line, "Rotulo nao definido.");
          return false;
        }
        instruction.immediate = target;
      }
    }
    return true;
  }

public:
  explicit AssemblyProgram(GJTecOS& terminal) : terminal(terminal) {}

  void run(char* source) {
    if (assemble(source)) {
      execute();
      terminal.put_char('\n');
    }
  }

  bool compile(char* source, Bytecode& code) {
    if (!assemble(source)) {
      return false;
    }

    constexpr unsigned int zero_flag = 4;
    unsigned int positions[instruction_limit + 1];
    unsigned int patches[instruction_limit]{};
    for (unsigned int i = 0; i < instruction_count; ++i) {
      const Instruction& instruction = instructions[i];
      positions[i] = code.position();
      switch (instruction.op) {
        case Op::mov:
        case Op::add:
        case Op::sub:
        case Op::cmp: {
          if (instruction.op != Op::mov) {
            code.emit(ByteOp::load, instruction.destination);
          }
          if (instruction.source_register >= 0) {
            code.emit(ByteOp::load, instruction.source_register);
          } else {
            code.emit(ByteOp::push, instruction.immediate);
          }
          if (instruction.op == Op::cmp) {
            code.emit(ByteOp::equal);
            code.emit(ByteOp::store, zero_flag);
          } else {
            if (instruction.op == Op::add || instruction.op == Op::sub) {
              code.emit(instruction.op == Op::add ? ByteOp::add : ByteOp::sub);
            }
            code.emit(ByteOp::store, instruction.destination);
            if (instruction.op != Op::mov) {
              code.emit(ByteOp::load, instruction.destination);
              code.emit(ByteOp::push, 0);
              code.emit(ByteOp::equal);
              code.emit(ByteOp::store, zero_flag);
            }
          }
          break;
        }
        case Op::jmp: patches[i] = code.branch(ByteOp::jump); break;
        case Op::jz:
        case Op::jnz:
          code.emit(ByteOp::load, zero_flag);
          patches[i] = code.branch(instruction.op == Op::jz ? ByteOp::nonzero : ByteOp::zero);
          break;
        case Op::call:
          switch (static_cast<Service>(instruction.immediate)) {
            case Service::imprimir_numero:
              code.emit(ByteOp::load, 0);
              code.emit(ByteOp::print_unsigned);
              break;
            case Service::imprimir_caractere:
              code.emit(ByteOp::load, 0);
              code.emit(ByteOp::print_ascii);
              break;
            case Service::nova_linha:
              code.emit(ByteOp::character, '\n');
              break;
          }
          break;
        case Op::ret: code.emit(ByteOp::stop); break;
      }
    }
    positions[instruction_count] = code.position();
    code.emit(ByteOp::stop);
    for (unsigned int i = 0; i < instruction_count; ++i) {
      if (patches[i] != 0) {
        code.patch(patches[i], positions[instructions[i].immediate]);
      }
    }
    return true;
  }

  static void show_library(GJTecOS& terminal) {
    terminal.printf("Assembly interpretado | registradores eax, ebx, ecx, edx\n");
    terminal.printf("mov, add, sub, cmp: registrador, registrador ou numero\n");
    terminal.printf("Numeros sem sinal em decimal ou hexadecimal (0x41).\n");
    terminal.printf("jmp, jz, jnz: rotulo. Declare com nome: e comente com ;\n");
    terminal.printf("call imprimir_numero    Exibe eax em decimal\n");
    terminal.printf("call imprimir_caractere Exibe o ASCII imprimivel de eax\n");
    terminal.printf("call nova_linha        Pula uma linha\n");
    terminal.printf("ret encerra o programa. Use letras minusculas na sintaxe.\n");
    terminal.printf("Exemplo: asmexemplo contagem contagem.asm\n");
    terminal.printf("Edite com editar contagem.asm e execute com asm contagem.asm.\n");
    terminal.printf("Compile com as contagem.asm contagem.gje. Use exec contagem.gje.\n");
  }

  static const char* example(const char* name) {
    if (equal(name, "contagem")) {
      return "mov eax, 3\n"
             "repetir:\n"
             "call imprimir_numero\n"
             "call nova_linha\n"
             "sub eax, 1\n"
             "jnz repetir\n"
             "ret\n";
    }
    if (equal(name, "letras")) {
      return "mov eax, 0x41\n"
             "repetir:\n"
             "call imprimir_caractere\n"
             "add eax, 1\n"
             "cmp eax, 0x44\n"
             "jnz repetir\n"
             "ret\n";
    }
    return nullptr;
  }
};

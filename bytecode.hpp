#pragma once

#include "c_library.hpp"
#include "hardware_info.hpp"
#include "station_game.hpp"

enum class ByteOp : char {
  push = 'p', load = 'l', store = 's', drop = 'd',
  add = '+', sub = '-', mul = '*', negate = '~', div = '/', rem = '%',
  bit_and = '&', bit_or = '|', bit_xor = '^',
  equal = '=', different = '!', less = '<', greater = '>',
  less_equal = 'm', greater_equal = 'g',
  jump = 'j', zero = 'z', nonzero = 'n',
  print_signed = 'i', print_unsigned = 'u', print_ascii = 'a',
  character = 'c', stop = 'x', string = 't', library = 'f',
  try_begin = 'h', try_end = 'e', raise = 'r', hardware_info = 'H',
  station_game = 'J'
};

class Bytecode {
  static constexpr char header[] = "GJBC1\n";
  static constexpr char digits[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  static constexpr unsigned int slots = 16;
  static constexpr unsigned int stack_limit = 64;
  static constexpr unsigned int execution_limit = 32768;
  static constexpr unsigned int handler_limit = 16;
  static constexpr unsigned int start = sizeof(header) - 1;

  char* output;
  unsigned int capacity;
  unsigned int size = 0;
  bool complete = true;

  struct Instruction {
    ByteOp op;
    uint32_t operand = 0;
    CLibrary::Text text{};
  };

  void put(char character) {
    if (size + 1 >= capacity) {
      complete = false;
      return;
    }
    output[size++] = character;
    output[size] = '\0';
  }

  static int digit(char character) {
    for (int i = 0; i < 64; ++i) {
      if (digits[i] == character) {
        return i;
      }
    }
    return -1;
  }

  static bool target_operand(ByteOp op) {
    return op == ByteOp::jump || op == ByteOp::zero || op == ByteOp::nonzero || op == ByteOp::try_begin;
  }

  static bool decode(const char*& code, Instruction& result) {
    if (*code == '\0') {
      return false;
    }
    result = {static_cast<ByteOp>(*code++), 0};
    switch (result.op) {
      case ByteOp::jump:
      case ByteOp::zero:
      case ByteOp::nonzero:
      case ByteOp::try_begin: {
        const int low = digit(*code);
        if (low < 0 || low >= 32) {
          return false;
        }
        ++code;
        const int high = digit(*code);
        if (high < 0 || high >= 32) {
          return false;
        }
        ++code;
        result.operand = low + (high << 5);
        return true;
      }
      case ByteOp::push:
      case ByteOp::string:
      case ByteOp::library:
      case ByteOp::character:
      case ByteOp::load:
      case ByteOp::store:
        for (unsigned int shift = 0; shift <= 30; shift += 5) {
          const int part = digit(*code);
          if (part < 0 || (shift == 30 && part > 3)) {
            return false;
          }
          ++code;
          result.operand |= static_cast<uint32_t>(part & 31) << shift;
          if (part < 32) {
            if (result.op == ByteOp::load || result.op == ByteOp::store) {
              return result.operand < slots;
            }
            if (result.op == ByteOp::library) {
              return result.operand < CLibrary::function_count;
            }
            if (result.op == ByteOp::string) {
              result.text = {code, result.operand};
              for (uint32_t i = 0; i < result.operand; ++i) {
                if (*code == '\0') {
                  return false;
                }
                ++code;
              }
            }
            return result.op != ByteOp::character || printable(result.operand);
          }
        }
        return false;
      case ByteOp::drop: case ByteOp::add: case ByteOp::sub: case ByteOp::mul:
      case ByteOp::negate: case ByteOp::equal: case ByteOp::different:
      case ByteOp::less: case ByteOp::greater: case ByteOp::less_equal: case ByteOp::greater_equal:
      case ByteOp::print_signed: case ByteOp::print_unsigned: case ByteOp::print_ascii:
      case ByteOp::div: case ByteOp::rem:
      case ByteOp::bit_and: case ByteOp::bit_or: case ByteOp::bit_xor:
      case ByteOp::try_end: case ByteOp::raise: case ByteOp::stop:
      case ByteOp::hardware_info:
      case ByteOp::station_game:
        return true;
    }
    return false;
  }

  static bool printable(uint32_t value) {
    return value == '\n' || (value >= ' ' && value <= '~');
  }

  static void print_number(GJTecOS& terminal, uint32_t value, bool signed_output) {
    if (signed_output && (value & 0x80000000u)) {
      terminal.put_char('-');
      value = 0u - value;
    }
    char buffer[10];
    unsigned int count = 0;
    do {
      buffer[count++] = '0' + value % 10;
      value /= 10;
    } while (value != 0);
    while (count != 0) {
      terminal.put_char(buffer[--count]);
    }
  }

  static uint32_t calculate(ByteOp op, uint32_t left, uint32_t right) {
    switch (op) {
      case ByteOp::add: return left + right;
      case ByteOp::sub: return left - right;
      case ByteOp::mul: return left * right;
      case ByteOp::bit_and: return left & right;
      case ByteOp::bit_or: return left | right;
      case ByteOp::bit_xor: return left ^ right;
      case ByteOp::equal: return left == right;
      case ByteOp::different: return left != right;
      case ByteOp::less: return static_cast<int>(left) < static_cast<int>(right);
      case ByteOp::greater: return static_cast<int>(left) > static_cast<int>(right);
      case ByteOp::less_equal: return static_cast<int>(left) <= static_cast<int>(right);
      case ByteOp::greater_equal: return static_cast<int>(left) >= static_cast<int>(right);
      default: return 0;
    }
  }

  static void show_hardware(GJTecOS& terminal, const FileSystem& filesystem) {
    const auto vendor_id = HardwareInfo::cpuid(0);
    char vendor[13]{};
    HardwareInfo::copy_register(vendor, vendor_id.ebx);
    HardwareInfo::copy_register(vendor + 4, vendor_id.edx);
    HardwareInfo::copy_register(vendor + 8, vendor_id.ecx);

    char model[49]{};
    if (HardwareInfo::cpuid(0x80000000).eax >= 0x80000004) {
      for (unsigned int i = 0; i < 3; ++i) {
        const auto part = HardwareInfo::cpuid(0x80000002 + i);
        HardwareInfo::copy_register(model + 16 * i, part.eax);
        HardwareInfo::copy_register(model + 16 * i + 4, part.ebx);
        HardwareInfo::copy_register(model + 16 * i + 8, part.ecx);
        HardwareInfo::copy_register(model + 16 * i + 12, part.edx);
      }
    }
    const char* name = model;
    while (*name == ' ') {
      ++name;
    }
    terminal.printf("Informacoes do computador\nArquitetura: x86-64\nProcessador: ");
    terminal.printf(*name ? name : "modelo indisponivel");
    terminal.printf("\nFabricante (CPUID): ");
    terminal.printf(vendor);
    terminal.printf("\nRAM (Multiboot): ");
    if (HardwareInfo::memory_available) {
      const uint64_t kib = static_cast<uint64_t>(HardwareInfo::lower_memory_kib) +
                           HardwareInfo::upper_memory_kib;
      print_number(terminal, (kib + 512) / 1024, false);
      terminal.printf(" MiB (aprox.)\n");
    } else {
      terminal.printf("indisponivel\n");
    }
    terminal.printf(filesystem.has_disk() ? "Disco de dados: conectado\n"
                                         : "Disco de dados: indisponivel\n");
  }

public:
  static const char* divide(ByteOp op, int left, int right, int& result) {
    if (right == 0) {
      return "Divisao por zero.";
    }
    if (left == (-2147483647 - 1) && right == -1) {
      return "Resultado da divisao fora do intervalo.";
    }
    result = op == ByteOp::div ? left / right : left % right;
    return "";
  }

  Bytecode(char* destination, unsigned int capacity) : output(destination), capacity(capacity) {
    for (unsigned int i = 0; i < start; ++i) {
      put(header[i]);
    }
  }

  unsigned int position() const { return size; }
  bool good() const { return complete; }

  void emit(ByteOp op) { put(static_cast<char>(op)); }

  void emit(ByteOp op, uint32_t operand) {
    emit(op);
    while (operand >= 32) {
      put(digits[(operand & 31) | 32]);
      operand >>= 5;
    }
    put(digits[operand]);
  }

  void emit_string(CLibrary::Text text) {
    emit(ByteOp::string, text.size);
    for (unsigned int i = 0; i < text.size; ++i) {
      put(text.data[i]);
    }
  }

  unsigned int branch(ByteOp op) {
    emit(op);
    const unsigned int address = position();
    put(digits[0]);
    put(digits[0]);
    return address;
  }

  void patch(unsigned int address, unsigned int target) {
    if (!complete || address + 1 >= size || target >= 1024) {
      complete = false;
      return;
    }
    output[address] = digits[target & 31];
    output[address + 1] = digits[target >> 5];
  }

  static const char* execute(GJTecOS& terminal, FileSystem& filesystem, const char* program) {
    for (unsigned int i = 0; i < start; ++i) {
      if (program[i] != header[i]) {
        return "Formato invalido. Compile o fonte com cc ou as.\n";
      }
    }

    bool boundaries[1024]{};
    const char* cursor = program + start;
    Instruction instruction;
    while (*cursor != '\0') {
      boundaries[cursor - program] = true;
      if (!decode(cursor, instruction)) {
        return "Executavel invalido.\n";
      }
    }
    const char* end = cursor;
    for (cursor = program + start; cursor < end;) {
      decode(cursor, instruction);
      if (target_operand(instruction.op) && !boundaries[instruction.operand]) {
        return "Destino de salto invalido.\n";
      }
    }

    uint32_t locals[slots]{};
    CLibrary::Value stack[stack_limit];
    CLibrary library(&filesystem);
    unsigned int depth = 0;
    struct Handler { unsigned int target; unsigned int depth; };
    Handler handlers[handler_limit];
    unsigned int handler_count = 0;
    cursor = program + start;
    for (unsigned int step = 0; step < execution_limit && cursor < end; ++step) {
      decode(cursor, instruction);
      const auto op = instruction.op;
      const auto value = instruction.operand;
      if (op == ByteOp::stop) {
        library.close_graphics();
        terminal.put_char('\n');
        return "";
      }
      if (op == ByteOp::hardware_info) {
        show_hardware(terminal, filesystem);
      } else if (op == ByteOp::station_game) {
        StationGame().play(terminal);
      } else if (op == ByteOp::try_begin) {
        if (handler_count == handler_limit || depth == stack_limit) {
          return "\nLimite de tratadores de excecao atingido.\n";
        }
        handlers[handler_count++] = {value, depth};
      } else if (op == ByteOp::try_end) {
        if (handler_count == 0) {
          return "\nTratador de excecao inexistente.\n";
        }
        --handler_count;
      } else if (op == ByteOp::jump) {
        cursor = program + value;
      } else if (op == ByteOp::push || op == ByteOp::load || op == ByteOp::string) {
        if (depth == stack_limit) {
          return "\nPilha do programa cheia.\n";
        }
        if (op == ByteOp::string) {
          stack[depth++] = {0, instruction.text};
        } else {
          stack[depth++] = {op == ByteOp::push ? value : locals[value], {}};
        }
      } else if (op == ByteOp::character) {
        terminal.put_char(static_cast<char>(value));
      } else if (op == ByteOp::library) {
        const unsigned int count = CLibrary::functions[value].count;
        if (count > depth || depth - count == stack_limit) {
          return "\nPilha invalida para chamada de biblioteca.\n";
        }
        depth -= count;
        uint32_t result = 0;
        const char* error = library.call(terminal, value, stack + depth, result);
        if (*error != '\0') {
          library.close_graphics();
          terminal.printf("\n");
          terminal.printf(error);
          return "\n";
        }
        stack[depth++] = {result, {}};
      } else {
        if (depth == 0) {
          return "\nPilha do programa vazia.\n";
        }
        const CLibrary::Value operand = stack[--depth];
        if (operand.text.data) {
          return "\nOperando inteiro esperado.\n";
        }
        const uint32_t top = operand.number;
        switch (op) {
          case ByteOp::store: locals[value] = top; break;
          case ByteOp::drop: break;
          case ByteOp::raise:
            if (handler_count == 0) {
              terminal.printf("\nExcecao C++ nao capturada: ");
              print_number(terminal, top, true);
              return "\n";
            }
            --handler_count;
            depth = handlers[handler_count].depth;
            cursor = program + handlers[handler_count].target;
            stack[depth++] = {top, {}};
            break;
          case ByteOp::negate: stack[depth++] = {0u - top, {}}; break;
          case ByteOp::zero: if (top == 0) cursor = program + value; break;
          case ByteOp::nonzero: if (top != 0) cursor = program + value; break;
          case ByteOp::print_signed:
          case ByteOp::print_unsigned:
            print_number(terminal, top, op == ByteOp::print_signed);
            break;
          case ByteOp::print_ascii:
            if (top >= ' ' && top <= '~') {
              terminal.put_char(static_cast<char>(top));
            }
            break;
          default:
            if (depth == 0) {
              return "\nOperando ausente.\n";
            }
            if (stack[depth - 1].text.data) {
              return "\nOperando inteiro esperado.\n";
            }
            if (op == ByteOp::div || op == ByteOp::rem) {
              int result = 0;
              const char* message = divide(op, static_cast<int>(stack[depth - 1].number),
                                           static_cast<int>(top), result);
              if (*message != '\0') {
                terminal.printf("\n");
                terminal.printf(message);
                return "\n";
              }
              stack[depth - 1].number = static_cast<uint32_t>(result);
            } else {
              stack[depth - 1].number = calculate(op, stack[depth - 1].number, top);
            }
            break;
        }
      }
    }
    return cursor == end ? "\nExecutavel sem instrucao de parada.\n"
                         : "\nLimite de execucao atingido.\n";
  }
};

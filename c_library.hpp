#pragma once

#include "program_memory.hpp"

class CLibrary {
public:
  enum class Header { stdio, stdlib, string, ctype, limits, stdint, stdbool, assert, gjmath, gjmem };
  struct Text {
    const char* data = nullptr;
    unsigned int size = 0;
  };
  struct Value {
    uint32_t number = 0;
    Text text{};
  };
  struct Function {
    const char* name;
    Header header;
    unsigned int count;
    unsigned int text_mask;
    const char* signature;
  };

  enum Id {
    putchar_fn, getchar_fn, abs_fn, atoi_fn, rand_fn, srand_fn,
    strlen_fn, strcmp_fn, strncmp_fn, strnlen_fn,
    isalnum_fn, isalpha_fn, isblank_fn, iscntrl_fn, isdigit_fn,
    isgraph_fn, islower_fn, isprint_fn, ispunct_fn, isspace_fn, isupper_fn, isxdigit_fn,
    tolower_fn, toupper_fn, assert_fn, min_fn, max_fn, clamp_fn, gcd_fn, isqrt_fn, ipow_fn, alloc_fn, resize_fn, release_fn, get_fn, set_fn
  };
  static constexpr Function functions[] = {
    {"putchar", Header::stdio, 1, 0, "putchar(c) - escreve um caractere"},
    {"getchar", Header::stdio, 0, 0, "getchar() - le uma tecla; Esc retorna EOF"},
    {"abs", Header::stdlib, 1, 0, "abs(n) - valor absoluto"},
    {"atoi", Header::stdlib, 1, 1, "atoi(texto) - converte o prefixo decimal"},
    {"rand", Header::stdlib, 0, 0, "rand() - gera um inteiro pseudoaleatorio"},
    {"srand", Header::stdlib, 1, 0, "srand(semente) - ajusta a semente de rand"},
    {"strlen", Header::string, 1, 1, "strlen(texto) - comprimento"},
    {"strcmp", Header::string, 2, 3, "strcmp(a, b) - ordem lexicografica"},
    {"strncmp", Header::string, 3, 3, "strncmp(a, b, n) - compara ate n caracteres"},
    {"strnlen", Header::string, 2, 1, "strnlen(texto, n) - comprimento limitado a n"},
    {"isalnum", Header::ctype, 1, 0, "isalnum(c) - letra ou digito"},
    {"isalpha", Header::ctype, 1, 0, "isalpha(c) - letra"},
    {"isblank", Header::ctype, 1, 0, "isblank(c) - espaco ou tabulacao"},
    {"iscntrl", Header::ctype, 1, 0, "iscntrl(c) - caractere de controle"},
    {"isdigit", Header::ctype, 1, 0, "isdigit(c) - digito decimal"},
    {"isgraph", Header::ctype, 1, 0, "isgraph(c) - caractere visivel sem espaco"},
    {"islower", Header::ctype, 1, 0, "islower(c) - letra minuscula"},
    {"isprint", Header::ctype, 1, 0, "isprint(c) - caractere imprimivel"},
    {"ispunct", Header::ctype, 1, 0, "ispunct(c) - pontuacao"},
    {"isspace", Header::ctype, 1, 0, "isspace(c) - espaco em branco"},
    {"isupper", Header::ctype, 1, 0, "isupper(c) - letra maiuscula"},
    {"isxdigit", Header::ctype, 1, 0, "isxdigit(c) - digito hexadecimal"},
    {"tolower", Header::ctype, 1, 0, "tolower(c) - converte para minuscula"},
    {"toupper", Header::ctype, 1, 0, "toupper(c) - converte para maiuscula"},
    {"assert", Header::assert, 1, 0, "assert(condicao) - interrompe se a condicao for zero"},
    {"imin", Header::gjmath, 2, 0, "imin(a, b) - menor inteiro"},
    {"imax", Header::gjmath, 2, 0, "imax(a, b) - maior inteiro"},
    {"iclamp", Header::gjmath, 3, 0, "iclamp(n, minimo, maximo) - limita o valor"},
    {"igcd", Header::gjmath, 2, 0, "igcd(a, b) - maximo divisor comum"},
    {"isqrt", Header::gjmath, 1, 0, "isqrt(n) - raiz quadrada inteira"},
    {"ipow", Header::gjmath, 2, 0, "ipow(base, expoente) - potencia inteira de 32 bits"},
    {"alloc_ints", Header::gjmem, 1, 0, "alloc_ints(n) - aloca n inteiros zerados e retorna ID"},
    {"resize_ints", Header::gjmem, 2, 0, "resize_ints(id, n) - redimensiona e preserva os valores"},
    {"free_ints", Header::gjmem, 1, 0, "free_ints(id) - libera o vetor"},
    {"get_int", Header::gjmem, 2, 0, "get_int(id, i) - le um inteiro pelo indice"},
    {"set_int", Header::gjmem, 3, 0, "set_int(id, i, n) - grava um inteiro pelo indice"},
  };
  static constexpr unsigned int function_count = sizeof(functions) / sizeof(functions[0]);
  static_assert(function_count == set_fn + 1);

  struct NamedHeader {
    const char* name;
    Header id;
  };
  static constexpr NamedHeader headers[] = {
    {"stdio.h", Header::stdio}, {"stdlib.h", Header::stdlib}, {"string.h", Header::string},
    {"ctype.h", Header::ctype}, {"limits.h", Header::limits}, {"stdint.h", Header::stdint},
    {"stdbool.h", Header::stdbool}, {"assert.h", Header::assert}, {"gjmath.h", Header::gjmath},
    {"gjmem.h", Header::gjmem},
  };

  struct Constant {
    const char* name;
    Header header;
    int value;
  };
  static constexpr Constant constants[] = {
    {"EOF", Header::stdio, -1}, {"RAND_MAX", Header::stdlib, 2147483647},
    {"CHAR_BIT", Header::limits, 8}, {"INT_MIN", Header::limits, -2147483647 - 1},
    {"INT_MAX", Header::limits, 2147483647}, {"UCHAR_MAX", Header::limits, 255},
    {"SCHAR_MIN", Header::limits, -128}, {"SCHAR_MAX", Header::limits, 127},
    {"INT32_MIN", Header::stdint, -2147483647 - 1}, {"INT32_MAX", Header::stdint, 2147483647},
    {"UINT8_MAX", Header::stdint, 255}, {"UINT16_MAX", Header::stdint, 65535},
    {"true", Header::stdbool, 1}, {"false", Header::stdbool, 0},
  };

private:
  uint32_t random_state = 1;
  ProgramMemory memory;

  struct Reader {
    Text text;
    unsigned int offset = 0;

    int next() {
      if (offset == text.size) {
        return 0;
      }
      int character = static_cast<uint8_t>(text.data[offset++]);
      if (character == '\\' && offset < text.size) {
        character = static_cast<uint8_t>(text.data[offset++]);
        if (character == 'n') return '\n';
        if (character == 't') return '\t';
        if (character == 'r') return '\r';
      }
      return character;
    }
  };

  static bool lower(int c) { return c >= 'a' && c <= 'z'; }
  static bool upper(int c) { return c >= 'A' && c <= 'Z'; }
  static bool digit(int c) { return c >= '0' && c <= '9'; }
  static bool space(int c) { return c == ' ' || (c >= '\t' && c <= '\r'); }

  static uint32_t magnitude(int value) {
    return value >= 0 ? static_cast<uint32_t>(value) : 0u - static_cast<uint32_t>(value);
  }

  static int decimal(Text text) {
    Reader reader{text};
    int character = reader.next();
    while (space(character)) {
      character = reader.next();
    }
    const bool negative = character == '-';
    if (negative || character == '+') {
      character = reader.next();
    }
    uint32_t number = 0;
    const uint32_t limit = negative ? 0x80000000u : 0x7fffffffu;
    while (digit(character)) {
      const unsigned int digit_value = character - '0';
      if (number > (limit - digit_value) / 10) {
        number = limit;
        break;
      }
      number = number * 10 + digit_value;
      character = reader.next();
    }
    return static_cast<int>(negative ? 0u - number : number);
  }

  static int compare(Text left, Text right, uint32_t limit) {
    Reader a{left}, b{right};
    for (uint32_t i = 0; i < limit; ++i) {
      const int x = a.next();
      const int y = b.next();
      if (x != y || x == 0) {
        return x - y;
      }
    }
    return 0;
  }

  static int length(Text text, uint32_t limit) {
    Reader reader{text};
    uint32_t size = 0;
    while (size < limit && reader.next() != 0) {
      ++size;
    }
    return size;
  }

  static int read_char(GJTecOS& terminal) {
    for (;;) {
      const int key = terminal.read_key(false);
      if (key == GJTecOS::Escape) {
        return -1;
      }
      if (key == '\n' || key == '\t' || (key >= ' ' && key <= '~')) {
        return key;
      }
    }
  }

public:
  static bool matches(const char* name, Text text) {
    unsigned int i = 0;
    for (; i < text.size && name[i] != '\0'; ++i) {
      if (name[i] != text.data[i]) {
        return false;
      }
    }
    return i == text.size && name[i] == '\0';
  }

  void reset() {
    random_state = 1;
    memory.reset();
  }

  const char* call(GJTecOS& terminal, unsigned int id, const Value* args, uint32_t& result) {
    for (unsigned int i = 0; i < functions[id].count; ++i) {
      if ((args[i].text.data != nullptr) != ((functions[id].text_mask & (1u << i)) != 0)) {
        return "Tipo de argumento invalido.";
      }
    }
    const int a = functions[id].count > 0 ? static_cast<int>(args[0].number) : 0;
    const int b = functions[id].count > 1 ? static_cast<int>(args[1].number) : 0;
    const bool alpha = lower(a) || upper(a);
    const bool graphical = a >= '!' && a <= '~';
    result = 0;

    switch (id) {
      case putchar_fn: {
        const unsigned int character = args[0].number & 255;
        if (character == '\t') {
          terminal.printf("    ");
        } else if (character == '\n' || (character >= ' ' && character <= '~')) {
          terminal.put_char(static_cast<char>(character));
        } else {
          result = static_cast<uint32_t>(-1);
          break;
        }
        result = character;
        break;
      }
      case getchar_fn: result = read_char(terminal); break;
      case abs_fn: result = magnitude(a); break;
      case atoi_fn: result = decimal(args[0].text); break;
      case rand_fn:
        random_state = random_state * 1664525u + 1013904223u;
        result = random_state >> 1;
        break;
      case srand_fn: random_state = args[0].number; break;
      case strlen_fn: result = length(args[0].text, args[0].text.size); break;
      case strnlen_fn: result = length(args[0].text, args[1].number); break;
      case strcmp_fn: result = compare(args[0].text, args[1].text, 0xffffffffu); break;
      case strncmp_fn: result = compare(args[0].text, args[1].text, args[2].number); break;
      case isalnum_fn: result = alpha || digit(a); break;
      case isalpha_fn: result = alpha; break;
      case isblank_fn: result = a == ' ' || a == '\t'; break;
      case iscntrl_fn: result = (a >= 0 && a < ' ') || a == 127; break;
      case isdigit_fn: result = digit(a); break;
      case isgraph_fn: result = graphical; break;
      case islower_fn: result = lower(a); break;
      case isprint_fn: result = a >= ' ' && a <= '~'; break;
      case ispunct_fn: result = graphical && !alpha && !digit(a); break;
      case isspace_fn: result = space(a); break;
      case isupper_fn: result = upper(a); break;
      case isxdigit_fn: result = digit(a) || (a >= 'a' && a <= 'f') || (a >= 'A' && a <= 'F'); break;
      case tolower_fn: result = upper(a) ? a + ('a' - 'A') : a; break;
      case toupper_fn: result = lower(a) ? a - ('a' - 'A') : a; break;
      case assert_fn:
        if (a == 0) return "assert: condicao falsa.";
        break;
      case min_fn: result = a < b ? a : b; break;
      case max_fn: result = a > b ? a : b; break;
      case clamp_fn: {
        const int maximum = args[2].number;
        if (b > maximum) return "iclamp: minimo maior que maximo.";
        result = a < b ? b : (a > maximum ? maximum : a);
        break;
      }
      case gcd_fn: {
        uint32_t x = magnitude(a), y = magnitude(b);
        while (y != 0) {
          const uint32_t remainder = x % y;
          x = y;
          y = remainder;
        }
        result = x;
        break;
      }
      case isqrt_fn: {
        if (a < 0) return "isqrt: numero negativo.";
        unsigned int low = 0, high = 46341;
        while (low + 1 < high) {
          const unsigned int middle = (low + high) / 2;
          if (middle * middle <= static_cast<unsigned int>(a)) {
            low = middle;
          } else {
            high = middle;
          }
        }
        result = low;
        break;
      }
      case ipow_fn: {
        if (b < 0) return "ipow: expoente negativo.";
        uint32_t base = args[0].number;
        unsigned int exponent = b;
        result = 1;
        while (exponent != 0) {
          if (exponent & 1) {
            result *= base;
          }
          exponent >>= 1;
          base *= base;
        }
        break;
      }
      case alloc_fn: return memory.allocate(args[0].number, result);
      case resize_fn: return memory.resize(args[0].number, args[1].number);
      case release_fn: return memory.release(args[0].number);
      case get_fn: return memory.access(args[0].number, args[1].number, result, false);
      case set_fn: {
        uint32_t value = args[2].number;
        return memory.access(args[0].number, args[1].number, value, true);
      }
    }
    return "";
  }

  static bool list(GJTecOS& terminal, Text header) {
    for (const auto& item : headers) {
      if (!matches(item.name, header)) {
        continue;
      }
      terminal.printf(item.name);
      terminal.printf("\n");
      if (item.id == Header::stdio) {
        terminal.printf("puts(\"Texto\"); imprime uma linha.\n");
        terminal.printf("printf(\"Valor: %d\\n\", valor); aceita um %d e %%.\n");
      } else if (item.id == Header::stdint) {
        terminal.printf("int32_t: alias de int neste ambiente.\n");
      }
      for (const auto& function : functions) {
        if (function.header == item.id) {
          terminal.printf(function.signature);
          terminal.printf("\n");
        }
      }
      for (const auto& constant : constants) {
        if (constant.header == item.id) {
          terminal.printf(constant.name);
          terminal.printf("  ");
        }
      }
      terminal.put_char('\n');
      return true;
    }
    return false;
  }
};

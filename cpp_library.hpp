#pragma once

#include "c_library.hpp"

class CppLibrary {
  struct Header {
    const char* name;
    const char* summary;
    const char* equivalent;
  };

  static constexpr Header headers[] = {
    {"iostream", "std::cout << texto, caractere, inteiro ou std::endl", nullptr},
    {"ostream", "std::endl em std::cout", nullptr},
    {"algorithm", "std::min(a, b), std::max(a, b), std::clamp(n, minimo, maximo)", nullptr},
    {"numeric", "std::gcd(a, b) e std::lcm(a, b) para inteiros", nullptr},
    {"limits", "std::numeric_limits<int>::min(), max() e lowest()", nullptr},
    {"string_view", "std::string_view(\"texto\").size(), length(), empty(), compare(\"texto\")", nullptr},
    {"cstdio", "std::puts, std::printf, std::putchar e std::getchar", "stdio.h"},
    {"cstdlib", "std::abs, std::atoi, std::rand e std::srand", "stdlib.h"},
    {"cstring", "std::strlen, std::strcmp e std::strncmp com literais", nullptr},
    {"cctype", "std::isalpha, std::isdigit, std::toupper e demais rotinas ASCII", "ctype.h"},
    {"cstdint", "std::int32_t e constantes INT32_MIN, INT32_MAX, UINT8_MAX, UINT16_MAX", nullptr},
    {"climits", "Limites de tipos inteiros via CHAR_BIT, INT_MIN e INT_MAX", "limits.h"},
    {"cassert", "assert(condicao) interrompe o programa se a condicao for falsa", nullptr},
    {"bit", "popcount, bit_width, has_single_bit, countl_zero, countr_zero, rotl e rotr", "gjbits.h"},
    {"gjfs.h", "Arquivos e pastas no disco do sistema", "gjfs.h"},
    {"gjtext.h", "Busca, CRC-32 e conversao de bases", "gjtext.h"},
    {"gjgfx.h", "Pixels, formas 2D e apresentacao de quadros", "gjgfx.h"},
    {"gj3d.h", "Vetores, camera, perspectiva e triangulos 3D", "gj3d.h"},
    {"gjmem.h", "Vetores de inteiros dinamicos com indices verificados", "gjmem.h"},
  };

public:
  static bool supports(CLibrary::Text name) {
    for (const auto& header : headers) {
      if (CLibrary::matches(header.name, name)) {
        return true;
      }
    }
    return false;
  }

  static int function_id(CLibrary::Text name) {
    if (CLibrary::matches("min", name)) return CLibrary::min_fn;
    if (CLibrary::matches("max", name)) return CLibrary::max_fn;
    if (CLibrary::matches("clamp", name)) return CLibrary::clamp_fn;
    if (CLibrary::matches("gcd", name)) return CLibrary::gcd_fn;
    if (CLibrary::matches("lcm", name)) return CLibrary::lcm_fn;
    if (CLibrary::matches("popcount", name)) return CLibrary::bit_count_fn;
    if (CLibrary::matches("bit_width", name)) return CLibrary::bit_width_fn;
    if (CLibrary::matches("has_single_bit", name)) return CLibrary::bit_single_fn;
    if (CLibrary::matches("countl_zero", name)) return CLibrary::bit_leading_fn;
    if (CLibrary::matches("countr_zero", name)) return CLibrary::bit_trailing_fn;
    if (CLibrary::matches("rotl", name)) return CLibrary::bit_rotl_fn;
    if (CLibrary::matches("rotr", name)) return CLibrary::bit_rotr_fn;

    // The C facilities exposed in std use the same implementation as clib.
    for (unsigned int i = 0; i <= CLibrary::toupper_fn; ++i) {
      if (i != CLibrary::strnlen_fn && CLibrary::matches(CLibrary::functions[i].name, name)) {
        return i;
      }
    }
    return -1;
  }

  static void show(GJTecOS& terminal, CLibrary::Text name) {
    if (name.size != 0) {
      for (const auto& header : headers) {
        if (CLibrary::matches(header.name, name)) {
          terminal.printf(header.summary);
          terminal.put_char('\n');
          if (header.equivalent) {
            terminal.printf("Detalhes das rotinas equivalentes: clib ");
            terminal.printf(header.equivalent);
            terminal.put_char('\n');
          }
          return;
        }
      }
      terminal.printf("Cabecalho indisponivel. Consulte cpplib.\n");
      return;
    }

    terminal.printf("Biblioteca C++ do GJ-TEC-OS | use cpplib <cabecalho>\n");
    for (const auto& header : headers) {
      terminal.printf(header.name);
      terminal.printf(" - ");
      terminal.printf(header.summary);
      terminal.put_char('\n');
    }
    terminal.printf("\nint, bool, const, textos e try/throw/catch com valores int.\n");
    terminal.printf("Exemplo: cppexemplo biblioteca.cpp\n");
    terminal.printf("Use cxx biblioteca.cpp biblioteca.gje e exec biblioteca.gje.\n");
  }

  static const char* example() {
    return
        "#include <iostream>\n"
        "#include <algorithm>\n"
        "#include <numeric>\n"
        "#include <string_view>\n"
        "#include <limits>\n"
        "#include <cstdint>\n"
        "#include <cassert>\n"
        "#include <gjmem.h>\n"
        "#include <bit>\n"
        "int main() {\n"
        "  const std::int32_t n = std::clamp(14, 0, 10);\n"
        "  bool ok = n;\n"
        "  int vetor = alloc_ints(1);\n"
        "  set_int(vetor, 0, n);\n"
        "  assert(ok == true);\n"
        "  assert(std::numeric_limits<int>::lowest() < 0);\n"
        "  assert(std::string_view(\"\").empty());\n"
        "  assert(std::string_view(\"abc\").compare(\"abd\") < 0);\n"
        "  std::cout << \"Limite: \" << n << std::endl;\n"
        "  std::cout << \"MDC: \" << std::gcd(84, 18) << '\\n';\n"
        "  std::cout << \"Letras: \" << std::string_view(\"GJ\").size() << std::endl;\n"
        "  try {\n"
        "    throw get_int(vetor, 0);\n"
        "  } catch (int erro) {\n"
        "    std::cout << \"Capturada: \" << erro << std::endl;\n"
        "  }\n"
        "  std::cout << \"Bits: \" << std::popcount(45) << std::endl;\n"
        "  std::cout << \"MMC: \" << std::lcm(12, 18) << std::endl;\n"
        "  free_ints(vetor);\n"
        "  return 0;\n"
        "}\n";
  }
};

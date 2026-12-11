#pragma once

#include "program_memory.hpp"
#include "filesystem.hpp"
#include "graphics.hpp"

class CLibrary {
public:
  enum class Header { stdio, stdlib, string, ctype, limits, stdint, stdbool, assert, gjmath, gjmem, gjfs, gjbits, gjtext, gjgfx, gj3d };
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
    tolower_fn, toupper_fn, assert_fn, min_fn, max_fn, clamp_fn, gcd_fn, isqrt_fn, ipow_fn, alloc_fn, resize_fn, release_fn, get_fn, set_fn,
    file_exists_fn, dir_exists_fn, file_size_fn, file_byte_fn, file_write_fn, file_append_fn,
    file_remove_fn, dir_make_fn, file_print_fn, bit_count_fn, bit_width_fn, bit_single_fn,
    bit_leading_fn, bit_trailing_fn, bit_rotl_fn, bit_rotr_fn, text_find_fn, text_crc32_fn,
    text_parse_fn, text_print_fn, lcm_fn,
    gfx_begin_fn, gfx_end_fn, gfx_width_fn, gfx_height_fn, gfx_rgb_fn,
    gfx_color_fn, gfx_clear_fn, gfx_pixel_fn, gfx_getpixel_fn,
    gfx_move_fn, gfx_line_fn, gfx_rect_fn, gfx_circle_fn, gfx_present_fn, gfx_wait_fn, gfx_key_fn,
    v3_fn, v3_free_fn, v3_get_fn, v3_add_fn, v3_sub_fn, v3_dot_fn, v3_cross_fn, v3_ry_fn, v3_len_fn,
    gfx_camera_fn, gfx_focal_fn, gfx_triangle_fn, gfx_wire_fn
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
    {"file_exists", Header::gjfs, 1, 1, "file_exists(nome) - verifica se um arquivo existe"},
    {"dir_exists", Header::gjfs, 1, 1, "dir_exists(nome) - verifica se uma pasta existe"},
    {"file_size", Header::gjfs, 1, 1, "file_size(nome) - tamanho do arquivo em bytes"},
    {"file_byte", Header::gjfs, 2, 1, "file_byte(nome, i) - le um byte; -1 no fim"},
    {"file_write", Header::gjfs, 2, 3, "file_write(nome, texto) - salva ou sobrescreve"},
    {"file_append", Header::gjfs, 2, 3, "file_append(nome, texto) - cria ou acrescenta"},
    {"file_remove", Header::gjfs, 1, 1, "file_remove(nome) - remove um arquivo"},
    {"dir_make", Header::gjfs, 1, 1, "dir_make(nome) - cria uma pasta"},
    {"file_print", Header::gjfs, 1, 1, "file_print(nome) - exibe o conteudo do arquivo"},
    {"bit_count", Header::gjbits, 1, 0, "bit_count(n) - quantidade de bits 1"},
    {"bit_width", Header::gjbits, 1, 0, "bit_width(n) - largura em bits"},
    {"bit_single", Header::gjbits, 1, 0, "bit_single(n) - verifica se ha um unico bit 1"},
    {"bit_leading", Header::gjbits, 1, 0, "bit_leading(n) - zeros no inicio"},
    {"bit_trailing", Header::gjbits, 1, 0, "bit_trailing(n) - zeros no fim"},
    {"bit_rotl", Header::gjbits, 2, 0, "bit_rotl(n, passos) - rotacao de 32 bits a esquerda"},
    {"bit_rotr", Header::gjbits, 2, 0, "bit_rotr(n, passos) - rotacao de 32 bits a direita"},
    {"text_find", Header::gjtext, 2, 3, "text_find(texto, busca) - indice ou -1"},
    {"text_crc32", Header::gjtext, 1, 1, "text_crc32(texto) - soma de verificacao CRC-32"},
    {"text_parse", Header::gjtext, 2, 1, "text_parse(texto, base) - converte bases de 2 a 36"},
    {"text_print", Header::gjtext, 1, 1, "text_print(texto) - exibe sem pular linha"},
    {"ilcm", Header::gjmath, 2, 0, "ilcm(a, b) - minimo multiplo comum"},
    {"gfx_begin", Header::gjgfx, 0, 0, "gfx_begin() - abre o modo grafico de 320x240"},
    {"gfx_end", Header::gjgfx, 0, 0, "gfx_end() - retorna ao console"},
    {"gfx_width", Header::gjgfx, 0, 0, "gfx_width() - largura da tela"},
    {"gfx_height", Header::gjgfx, 0, 0, "gfx_height() - altura da tela"},
    {"gfx_rgb", Header::gjgfx, 3, 0, "gfx_rgb(r, g, b) - cor com componentes de 0 a 255"},
    {"gfx_color", Header::gjgfx, 1, 0, "gfx_color(cor) - seleciona a cor do desenho"},
    {"gfx_clear", Header::gjgfx, 1, 0, "gfx_clear(cor) - limpa a imagem e a profundidade"},
    {"gfx_pixel", Header::gjgfx, 2, 0, "gfx_pixel(x, y) - desenha um pixel"},
    {"gfx_getpixel", Header::gjgfx, 2, 0, "gfx_getpixel(x, y) - le a cor do buffer"},
    {"gfx_move", Header::gjgfx, 2, 0, "gfx_move(x, y) - posiciona o cursor grafico"},
    {"gfx_line", Header::gjgfx, 2, 0, "gfx_line(x, y) - desenha e move o cursor grafico"},
    {"gfx_rect", Header::gjgfx, 2, 0, "gfx_rect(largura, altura) - retangulo preenchido"},
    {"gfx_circle", Header::gjgfx, 1, 0, "gfx_circle(raio) - circunferencia centrada no cursor"},
    {"gfx_present", Header::gjgfx, 0, 0, "gfx_present() - apresenta a imagem na tela"},
    {"gfx_wait", Header::gjgfx, 0, 0, "gfx_wait() - aguarda Esc"},
    {"gfx_key", Header::gjgfx, 0, 0, "gfx_key() - aguarda uma tecla e retorna seu codigo"},
    {"v3", Header::gj3d, 3, 0, "v3(x, y, z) - cria um vetor 3D e retorna seu ID"},
    {"v3_free", Header::gj3d, 1, 0, "v3_free(id) - libera o vetor"},
    {"v3_get", Header::gj3d, 2, 0, "v3_get(id, eixo) - le x, y ou z (0, 1, 2)"},
    {"v3_add", Header::gj3d, 2, 0, "v3_add(a, b) - soma e cria um vetor"},
    {"v3_sub", Header::gj3d, 2, 0, "v3_sub(a, b) - subtrai e cria um vetor"},
    {"v3_dot", Header::gj3d, 2, 0, "v3_dot(a, b) - produto escalar"},
    {"v3_cross", Header::gj3d, 2, 0, "v3_cross(a, b) - produto vetorial"},
    {"v3_ry", Header::gj3d, 2, 0, "v3_ry(id, graus) - cria vetor rotacionado no eixo Y"},
    {"v3_len", Header::gj3d, 1, 0, "v3_len(id) - comprimento inteiro do vetor"},
    {"gfx_camera", Header::gj3d, 3, 0, "gfx_camera(x, y, z) - posiciona a camera"},
    {"gfx_focal", Header::gj3d, 1, 0, "gfx_focal(pixels) - ajusta a perspectiva"},
    {"gfx_triangle", Header::gj3d, 3, 0, "gfx_triangle(a, b, c) - triangulo 3D com profundidade"},
    {"gfx_wire", Header::gj3d, 3, 0, "gfx_wire(a, b, c) - contorno de triangulo 3D"},
  };
  static constexpr unsigned int function_count = sizeof(functions) / sizeof(functions[0]);
  static_assert(function_count == gfx_wire_fn + 1);

  struct NamedHeader {
    const char* name;
    Header id;
  };
  static constexpr NamedHeader headers[] = {
    {"stdio.h", Header::stdio}, {"stdlib.h", Header::stdlib}, {"string.h", Header::string},
    {"ctype.h", Header::ctype}, {"limits.h", Header::limits}, {"stdint.h", Header::stdint},
    {"stdbool.h", Header::stdbool}, {"assert.h", Header::assert}, {"gjmath.h", Header::gjmath},
    {"gjmem.h", Header::gjmem}, {"gjfs.h", Header::gjfs}, {"gjbits.h", Header::gjbits},
    {"gjtext.h", Header::gjtext}, {"gjgfx.h", Header::gjgfx}, {"gj3d.h", Header::gj3d},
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
  Graphics graphics;
  FileSystem* filesystem;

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

  static uint32_t gcd(uint32_t x, uint32_t y) {
    while (y != 0) {
      const uint32_t remainder = x % y;
      x = y;
      y = remainder;
    }
    return x;
  }

  static unsigned int raw_length(const char* text) {
    unsigned int size = 0;
    while (text[size] != '\0') {
      ++size;
    }
    return size;
  }

  static void print_character(GJTecOS& terminal, unsigned int character) {
    if (character == '\t') {
      terminal.printf("    ");
    } else if (character == '\n' || (character >= ' ' && character <= '~')) {
      terminal.put_char(static_cast<char>(character));
    }
  }

  static bool decode(Text source, char* destination, unsigned int capacity) {
    Reader reader{source};
    unsigned int size = 0;
    for (int character = reader.next(); character != 0; character = reader.next()) {
      if (size + 1 == capacity) {
        return false;
      }
      destination[size++] = static_cast<char>(character);
    }
    destination[size] = '\0';
    return true;
  }

  const char* file_call(GJTecOS& terminal, unsigned int id, const Value* args, uint32_t& result) {
    char name[24];
    if (!filesystem || !filesystem->has_disk()) {
      return "Disco do sistema indisponivel.";
    }
    if (!decode(args[0].text, name, sizeof(name)) || !FileSystem::accepts_name(name)) {
      return "Nome invalido no diretorio atual.";
    }
    const char* previous = filesystem->file_text(name);
    switch (id) {
      case file_exists_fn: result = previous != nullptr; return "";
      case dir_exists_fn: result = filesystem->directory_exists(name); return "";
      case dir_make_fn: return filesystem->make_directory(name);
      case file_remove_fn: return filesystem->remove_file(name);
      case file_write_fn:
      case file_append_fn: {
        char content[FileSystem::text_capacity];
        unsigned int offset = 0;
        if (id == file_append_fn && previous) {
          for (; previous[offset] != '\0'; ++offset) {
            content[offset] = previous[offset];
          }
        }
        if (!decode(args[1].text, content + offset, sizeof(content) - offset)) {
          return "Texto excede a capacidade do arquivo.";
        }
        return filesystem->write(name, content);
      }
    }
    if (!previous) {
      return "Arquivo inexistente.";
    }
    const unsigned int size = raw_length(previous);
    if (id == file_size_fn) {
      result = size;
    } else if (id == file_byte_fn) {
      result = args[1].number < size ? static_cast<uint8_t>(previous[args[1].number]) : 0xffffffffu;
    } else {
      for (unsigned int i = 0; i < size; ++i) {
        print_character(terminal, static_cast<uint8_t>(previous[i]));
      }
      result = size;
    }
    return "";
  }

  static uint32_t text_find(Text text, Text pattern) {
    Reader start{text};
    uint32_t position = 0;
    for (;;) {
      Reader subject = start;
      Reader search{pattern};
      int character;
      do {
        character = search.next();
        if (character == 0) {
          return position;
        }
      } while (character == subject.next());
      if (start.next() == 0) {
        return 0xffffffffu;
      }
      ++position;
    }
  }

  static const char* text_parse(Text text, unsigned int base, uint32_t& result) {
    if (base < 2 || base > 36) {
      return "Base deve estar entre 2 e 36.";
    }
    Reader reader{text};
    int character = reader.next();
    while (space(character)) {
      character = reader.next();
    }
    const bool negative = character == '-';
    if (negative || character == '+') {
      character = reader.next();
    }
    const int first = character;
    const uint32_t limit = negative ? 0x80000000u : 0x7fffffffu;
    while (character != 0 && !space(character)) {
      unsigned int value = 36;
      if (digit(character)) value = character - '0';
      else if (lower(character)) value = character - 'a' + 10;
      else if (upper(character)) value = character - 'A' + 10;
      if (value >= base || result > (limit - value) / base) {
        return "Inteiro invalido ou fora do intervalo.";
      }
      result = result * base + value;
      character = reader.next();
    }
    while (space(character)) {
      character = reader.next();
    }
    if (first == 0 || space(first) || character != 0) {
      return "Inteiro invalido.";
    }
    if (negative) {
      result = 0u - result;
    }
    return "";
  }

  const char* graphics_call(GJTecOS& terminal, unsigned int id, const Value* args, uint32_t& result) {
    const auto& function = functions[id];
    const int a = function.count > 0 ? static_cast<int>(args[0].number) : 0;
    const int b = function.count > 1 ? static_cast<int>(args[1].number) : 0;
    const int c = function.count > 2 ? static_cast<int>(args[2].number) : 0;
    switch (id) {
      case gfx_begin_fn: return graphics.begin();
      case gfx_end_fn: graphics.end(); return "";
      case gfx_width_fn: result = Graphics::width; return "";
      case gfx_height_fn: result = Graphics::height; return "";
      case gfx_rgb_fn:
        if ((args[0].number | args[1].number | args[2].number) > 255) {
          return "Componentes RGB devem estar entre 0 e 255.";
        }
        result = (args[0].number << 16) | (args[1].number << 8) | args[2].number;
        return "";
      case v3_fn: return graphics.vector({a, b, c}, result);
      case v3_free_fn: return graphics.release_vector(a);
      case v3_get_fn: return graphics.vector_component(a, b, result);
      case v3_add_fn: case v3_sub_fn: return graphics.combine_vectors(a, b, id == v3_sub_fn, result);
      case v3_dot_fn: return graphics.dot(a, b, result);
      case v3_cross_fn: return graphics.cross(a, b, result);
      case v3_ry_fn: return graphics.rotate_y(a, b, result);
      case v3_len_fn: return graphics.vector_length(a, result);
    }
    if (!graphics.active()) {
      return "Inicie o modo grafico com gfx_begin.";
    }
    switch (id) {
      case gfx_color_fn: graphics.set_color(a); return "";
      case gfx_clear_fn: graphics.clear(a); return "";
      case gfx_pixel_fn: return graphics.pixel(a, b);
      case gfx_getpixel_fn: return graphics.get_pixel(a, b, result);
      case gfx_move_fn: return graphics.move(a, b);
      case gfx_line_fn: return graphics.line(a, b);
      case gfx_rect_fn: return graphics.rectangle(a, b);
      case gfx_circle_fn: return graphics.circle(a);
      case gfx_present_fn: graphics.present(); return "";
      case gfx_wait_fn:
        while (terminal.read_key(false) != GJTecOS::Escape) {}
        return "";
      case gfx_key_fn: result = terminal.read_key(true); return "";
      case gfx_camera_fn: return graphics.set_camera(a, b, c);
      case gfx_focal_fn: return graphics.set_focal(a);
      case gfx_triangle_fn: case gfx_wire_fn: return graphics.triangle(a, b, c, id == gfx_wire_fn);
    }
    return "Rotina grafica desconhecida.";
  }

public:
  explicit CLibrary(FileSystem* filesystem = nullptr) : filesystem(filesystem) {}

  void close_graphics() { graphics.end(); }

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
    graphics.reset();
  }

  const char* call(GJTecOS& terminal, unsigned int id, const Value* args, uint32_t& result) {
    for (unsigned int i = 0; i < functions[id].count; ++i) {
      if ((args[i].text.data != nullptr) != ((functions[id].text_mask & (1u << i)) != 0)) {
        return "Tipo de argumento invalido.";
      }
    }
    result = 0;
    if (id >= gfx_begin_fn) {
      return graphics_call(terminal, id, args, result);
    }
    const int a = functions[id].count > 0 ? static_cast<int>(args[0].number) : 0;
    const int b = functions[id].count > 1 ? static_cast<int>(args[1].number) : 0;
    const bool alpha = lower(a) || upper(a);
    const bool graphical = a >= '!' && a <= '~';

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
      case gcd_fn: result = gcd(magnitude(a), magnitude(b)); break;
      case lcm_fn: {
        if (a == 0 || b == 0) break;
        const uint32_t x = magnitude(a), y = magnitude(b);
        const uint64_t multiple = static_cast<uint64_t>(x / gcd(x, y)) * y;
        if (multiple > 0x7fffffffu) return "Multiplo comum fora do intervalo.";
        result = multiple;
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
      case file_exists_fn: case dir_exists_fn: case file_size_fn:
      case file_byte_fn: case file_write_fn: case file_append_fn:
      case file_remove_fn: case dir_make_fn: case file_print_fn:
        return file_call(terminal, id, args, result);
      case bit_count_fn: {
        for (uint32_t bits = args[0].number; bits != 0; bits &= bits - 1) {
          ++result;
        }
        break;
      }
      case bit_width_fn: result = a == 0 ? 0 : 32 - __builtin_clz(args[0].number); break;
      case bit_single_fn: result = a != 0 && (args[0].number & (args[0].number - 1)) == 0; break;
      case bit_leading_fn: result = a == 0 ? 32 : __builtin_clz(args[0].number); break;
      case bit_trailing_fn: result = a == 0 ? 32 : __builtin_ctz(args[0].number); break;
      case bit_rotl_fn:
      case bit_rotr_fn: {
        const uint32_t bits = args[0].number;
        const uint32_t distance = (id == bit_rotl_fn ? args[1].number : 0u - args[1].number) & 31;
        result = (bits << distance) | (bits >> ((0u - distance) & 31));
        break;
      }
      case text_find_fn: result = text_find(args[0].text, args[1].text); break;
      case text_crc32_fn: {
        Reader reader{args[0].text};
        uint32_t crc = 0xffffffffu;
        for (int character = reader.next(); character != 0; character = reader.next()) {
          crc ^= character;
          for (unsigned int bit = 0; bit < 8; ++bit) {
            crc = (crc >> 1) ^ ((crc & 1) ? 0xedb88320u : 0);
          }
        }
        result = ~crc;
        break;
      }
      case text_parse_fn: return text_parse(args[0].text, args[1].number, result);
      case text_print_fn: {
        Reader reader{args[0].text};
        for (int character = reader.next(); character != 0; character = reader.next()) {
          print_character(terminal, character);
          ++result;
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

  static bool list(GJTecOS& terminal, Text header, bool include_source_features = true) {
    for (const auto& item : headers) {
      if (!matches(item.name, header)) {
        continue;
      }
      terminal.printf(item.name);
      terminal.printf("\n");
      if (include_source_features && item.id == Header::stdio) {
        terminal.printf("puts(\"Texto\"); imprime uma linha.\n");
        terminal.printf("printf(\"Valor: %d\\n\", valor); aceita um %d e %%.\n");
      } else if (include_source_features && item.id == Header::stdint) {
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

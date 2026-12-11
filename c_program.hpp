#pragma once

#include "bytecode.hpp"
#include "cpp_library.hpp"

class CProgram {
  using Name = CLibrary::Text;

  struct Variable {
    Name name;
    int value;
    bool immutable;
    bool boolean;
  };

  static constexpr unsigned int variable_limit = 16;
  static constexpr unsigned int step_limit = 4096;
  GJTecOS& terminal;
  bool cpp;
  Bytecode* compiler = nullptr;
  CLibrary library;
  bool evaluating = false;
  const char* cursor = nullptr;
  const char* error_at = nullptr;
  const char* error = nullptr;
  Variable variables[variable_limit];
  unsigned int variable_count = 0;
  unsigned int steps = 0;
  bool returned = false;
  bool pending_exception = false;
  int thrown_value = 0;

  static bool letter(char value) {
    return (value >= 'a' && value <= 'z') || (value >= 'A' && value <= 'Z') || value == '_';
  }

  static bool digit(char value) {
    return value >= '0' && value <= '9';
  }

  static bool identifier_char(char value) {
    return letter(value) || digit(value);
  }

  static bool equal(Name left, Name right) {
    if (left.size != right.size) {
      return false;
    }
    for (unsigned int i = 0; i < left.size; ++i) {
      if (left.data[i] != right.data[i]) {
        return false;
      }
    }
    return true;
  }

  static bool prefix(const char* text, const char* pattern) {
    while (*pattern != '\0' && *text == *pattern) {
      ++text;
      ++pattern;
    }
    return *pattern == '\0';
  }

  void fail(const char* message) {
    if (!error) {
      error_at = cursor;
      error = message;
    }
  }

  void skip() {
    for (;;) {
      while (*cursor == ' ' || *cursor == '\t' || *cursor == '\n' || *cursor == '\r') {
        ++cursor;
      }
      if (prefix(cursor, "//")) {
        while (*cursor != '\0' && *cursor != '\n') {
          ++cursor;
        }
      } else if (prefix(cursor, "/*")) {
        cursor += 2;
        while (*cursor != '\0' && !prefix(cursor, "*/")) {
          ++cursor;
        }
        if (*cursor == '\0') {
          fail("Comentario sem fechamento.");
          return;
        }
        cursor += 2;
      } else {
        return;
      }
    }
  }

  bool take(char symbol) {
    skip();
    if (*cursor != symbol) {
      return false;
    }
    ++cursor;
    return true;
  }

  void expect(char symbol, const char* message) {
    if (!take(symbol)) {
      fail(message);
    }
  }

  bool word(const char* keyword) {
    skip();
    const char* end = cursor;
    while (*keyword != '\0' && *end == *keyword) {
      ++end;
      ++keyword;
    }
    if (*keyword != '\0' || identifier_char(*end)) {
      return false;
    }
    cursor = end;
    return true;
  }

  Name name() {
    skip();
    Name result{cursor, 0};
    if (!letter(*cursor)) {
      fail("Identificador esperado.");
      return result;
    }
    while (identifier_char(*cursor)) {
      ++cursor;
      ++result.size;
    }
    return result;
  }

  int variable(Name identifier) const {
    for (unsigned int i = 0; i < variable_count; ++i) {
      if (equal(variables[i].name, identifier)) {
        return i;
      }
    }
    return -1;
  }

  CLibrary::Text literal() {
    if (!take('"')) {
      fail("Argumento deve ser um texto entre aspas.");
      return {};
    }
    const char* start = cursor;
    while (*cursor != '\0' && *cursor != '\n' && *cursor != '"') {
      if (*cursor == '\\') {
        ++cursor;
        if (*cursor != 'n' && *cursor != 't' && *cursor != 'r' &&
            *cursor != '\\' && *cursor != '"') {
          fail("Escape de texto invalido.");
          return {};
        }
      }
      ++cursor;
    }
    if (*cursor != '"') {
      fail("Texto sem aspas de fechamento.");
      return {};
    }
    const CLibrary::Text text{start, static_cast<unsigned int>(cursor - start)};
    ++cursor;
    return text;
  }

  bool token(const char* symbol) {
    skip();
    if (!prefix(cursor, symbol)) {
      return false;
    }
    while (*symbol++ != '\0') {
      ++cursor;
    }
    return true;
  }

  bool std_prefix() {
    const char* start = cursor;
    if (cpp && word("std") && token("::")) {
      return true;
    }
    cursor = start;
    return false;
  }

  bool std_word(const char* keyword) {
    const char* start = cursor;
    if (std_prefix() && word(keyword)) {
      return true;
    }
    cursor = start;
    return false;
  }

  int invoke(unsigned int id, const CLibrary::Value* args) {
    if (error) {
      return 0;
    }
    if (compiler) {
      compiler->emit(ByteOp::library, id);
    } else if (evaluating) {
      uint32_t result = 0;
      const char* message = library.call(terminal, id, args, result);
      if (*message != '\0') {
        fail(message);
      }
      return static_cast<int>(result);
    }
    return 0;
  }

  void emit_text(CLibrary::Text text) {
    if (compiler && !error) {
      compiler->emit_string(text);
    }
  }

  int function(Name identifier, bool qualified) {
    int id = qualified ? CppLibrary::function_id(identifier) : -1;
    if (!qualified) {
      for (unsigned int i = 0; i < CLibrary::function_count; ++i) {
        if (CLibrary::matches(CLibrary::functions[i].name, identifier)) {
          id = i;
          break;
        }
      }
    }
    if (id < 0) {
      fail(qualified ? "Funcao std desconhecida. Consulte cpplib."
                     : "Funcao de biblioteca desconhecida. Consulte clib.");
      return 0;
    }
    const auto& function = CLibrary::functions[id];
    CLibrary::Value args[3]{};
    for (unsigned int i = 0; i < function.count && !error; ++i) {
      if (i != 0) {
        expect(',', "Esperado ',' entre argumentos.");
      }
      if (function.text_mask & (1u << i)) {
        args[i].text = literal();
        emit_text(args[i].text);
      } else {
        args[i].number = expression();
      }
    }
    expect(')', "Esperado ')' na chamada da biblioteca.");
    return invoke(id, args);
  }

  int constant(int value) {
    if (compiler) {
      compiler->emit(ByteOp::push, static_cast<uint32_t>(value));
    }
    return value;
  }

  int numeric_limits() {
    if (!take('<') || !word("int") || !take('>') || !token("::")) {
      fail("Use std::numeric_limits<int>::min(), max() ou lowest().");
      return 0;
    }
    int value;
    if (word("max")) {
      value = 2147483647;
    } else if (word("min") || word("lowest")) {
      value = -2147483647 - 1;
    } else {
      fail("Membro de numeric_limits indisponivel.");
      return 0;
    }
    expect('(', "Esperado '(' em numeric_limits.");
    expect(')', "Esperado ')' em numeric_limits.");
    return constant(value);
  }

  int string_view() {
    expect('(', "Use std::string_view(\"texto\").");
    CLibrary::Value args[2]{};
    args[0].text = literal();
    expect(')', "Esperado ')' apos o texto.");
    expect('.', "Esperado metodo de string_view.");
    if (error) {
      return 0;
    }
    emit_text(args[0].text);
    if (word("size") || word("length")) {
      expect('(', "Esperado '(' em string_view.");
      expect(')', "Esperado ')' em string_view.");
      return invoke(CLibrary::strlen_fn, args);
    }
    if (word("empty")) {
      expect('(', "Esperado '(' em string_view.");
      expect(')', "Esperado ')' em string_view.");
      const int value = invoke(CLibrary::strlen_fn, args);
      constant(0);
      emit(ByteOp::equal);
      return value == 0;
    }
    if (word("compare")) {
      expect('(', "Esperado '(' em compare.");
      args[1].text = literal();
      expect(')', "Esperado ')' em compare.");
      emit_text(args[1].text);
      return invoke(CLibrary::strcmp_fn, args);
    }
    fail("Metodo de string_view indisponivel.");
    return 0;
  }

  int evaluate(bool execute) {
    evaluating = execute;
    const int result = expression();
    evaluating = false;
    return result;
  }

  int character_literal() {
    if (*cursor == '\0' || *cursor == '\n' || *cursor == '\'') {
      fail("Literal de caractere invalido.");
      return 0;
    }
    uint32_t value = static_cast<uint8_t>(*cursor++);
    if (value == '\\') {
      switch (*cursor) {
        case 'n': value = '\n'; break;
        case 't': value = '\t'; break;
        case 'r': value = '\r'; break;
        case '0': value = '\0'; break;
        case '\'': value = '\''; break;
        case '\\': value = '\\'; break;
        default: fail("Escape de caractere invalido."); return 0;
      }
      ++cursor;
    }
    if (*cursor != '\'') {
      fail("Esperada aspa simples no fim do caractere.");
      return 0;
    }
    ++cursor;
    return static_cast<int>(value);
  }

  int primary() {
    skip();
    if (take('(')) {
      const int value = expression();
      expect(')', "Esperado ')'.");
      return value;
    }
    if (take('\'')) {
      return constant(character_literal());
    }
    if (digit(*cursor)) {
      uint32_t value = 0;
      while (digit(*cursor)) {
        const uint32_t next = *cursor++ - '0';
        if (value > (0x7fffffffu - next) / 10) {
          fail("Numero inteiro fora do limite.");
          return 0;
        }
        value = value * 10 + next;
      }
      return constant(static_cast<int>(value));
    }
    const bool qualified = std_prefix();
    const Name identifier = name();
    if (qualified && CLibrary::matches("numeric_limits", identifier)) {
      return numeric_limits();
    }
    if (qualified && CLibrary::matches("string_view", identifier)) {
      return string_view();
    }
    if (take('(')) {
      return function(identifier, qualified);
    }
    if (qualified) {
      fail("Nome std desconhecido. Consulte cpplib.");
      return 0;
    }
    for (const auto& constant : CLibrary::constants) {
      if (CLibrary::matches(constant.name, identifier)) {
        if (compiler) {
          compiler->emit(ByteOp::push, static_cast<uint32_t>(constant.value));
        }
        return constant.value;
      }
    }
    const int index = variable(identifier);
    if (index < 0) {
      fail("Variavel nao declarada.");
      return 0;
    }
    if (compiler) {
      compiler->emit(ByteOp::load, index);
    }
    return variables[index].value;
  }

  int unary() {
    if (take('!')) {
      const int operand = unary();
      constant(0);
      emit(ByteOp::equal);
      return operand == 0;
    }
    if (take('-')) {
      const int operand = unary();
      emit(ByteOp::negate);
      return static_cast<int>(0u - static_cast<uint32_t>(operand));
    }
    return primary();
  }

  int product() {
    int value = unary();
    while (!error) {
      if (take('*')) {
        value = static_cast<int>(static_cast<uint32_t>(value) * static_cast<uint32_t>(unary()));
        emit(ByteOp::mul);
        continue;
      }
      ByteOp operation;
      if (take('/')) {
        operation = ByteOp::div;
      } else if (take('%')) {
        operation = ByteOp::rem;
      } else {
        break;
      }
      const int divisor = unary();
      emit(operation);
      if (evaluating && !error) {
        const char* message = Bytecode::divide(operation, value, divisor, value);
        if (*message != '\0') {
          fail(message);
        }
      }
    }
    return value;
  }

  int sum() {
    int value = product();
    while (!error) {
      if (take('+')) {
        value = static_cast<int>(static_cast<uint32_t>(value) + static_cast<uint32_t>(product()));
        emit(ByteOp::add);
      } else if (take('-')) {
        value = static_cast<int>(static_cast<uint32_t>(value) - static_cast<uint32_t>(product()));
        emit(ByteOp::sub);
      } else {
        break;
      }
    }
    return value;
  }

  int relational() {
    int left = sum();
    while (!error) {
      skip();
      if (cpp && prefix(cursor, "<<")) {
        break;
      }
      if (prefix(cursor, "<=")) {
        cursor += 2;
        left = left <= sum();
        emit(ByteOp::less_equal);
      } else if (prefix(cursor, ">=")) {
        cursor += 2;
        left = left >= sum();
        emit(ByteOp::greater_equal);
      } else if (take('<')) {
        left = left < sum();
        emit(ByteOp::less);
      } else if (take('>')) {
        left = left > sum();
        emit(ByteOp::greater);
      } else {
        break;
      }
    }
    return left;
  }

  int expression() {
    int left = relational();
    while (!error) {
      skip();
      if (prefix(cursor, "==")) {
        cursor += 2;
        left = left == relational();
        emit(ByteOp::equal);
      } else if (prefix(cursor, "!=")) {
        cursor += 2;
        left = left != relational();
        emit(ByteOp::different);
      } else {
        break;
      }
    }
    return left;
  }

  int boolean_value(int value) {
    constant(0);
    emit(ByteOp::different);
    return value != 0;
  }

  void declaration(bool execute, bool immutable, bool boolean) {
    const Name identifier = name();
    if (error) {
      return;
    }
    if (variable(identifier) >= 0 || variable_count == variable_limit) {
      fail("Variavel duplicada ou limite de variaveis atingido.");
      return;
    }
    const bool initialized = take('=');
    if (immutable && !initialized) {
      fail("Variavel const exige um valor inicial.");
      return;
    }
    int value = initialized ? evaluate(execute) : 0;
    if (boolean && initialized) {
      value = boolean_value(value);
    }
    if (compiler && initialized) {
      compiler->emit(ByteOp::store, variable_count);
    }
    expect(';', "Esperado ';' apos a declaracao.");
    if (!error) {
      variables[variable_count++] = {identifier, value, immutable, boolean};
    }
  }

  static void print_number(GJTecOS& terminal, int value) {
    uint32_t magnitude = static_cast<uint32_t>(value);
    if (value < 0) {
      terminal.put_char('-');
      magnitude = 0u - magnitude;
    }
    char digits[10];
    unsigned int count = 0;
    do {
      digits[count++] = '0' + magnitude % 10;
      magnitude /= 10;
    } while (magnitude != 0);
    while (count > 0) {
      terminal.put_char(digits[--count]);
    }
  }

  // The strings live in the saved source. Validate them before rendering.
  void output(bool formatted, bool execute) {
    expect('(', "Esperado '('.");
    if (error || !take('"')) {
      fail("Texto entre aspas esperado.");
      return;
    }
    const char* start = cursor;
    unsigned int conversions = 0;
    while (*cursor != '\0' && *cursor != '\n' && *cursor != '"') {
      if (*cursor == '\\') {
        ++cursor;
        if (*cursor != 'n' && *cursor != '\\' && *cursor != '"') {
          fail("Escape de texto invalido.");
          return;
        }
      } else if (formatted && *cursor == '%') {
        ++cursor;
        if (*cursor == 'd') {
          if (++conversions > 1) {
            fail("printf aceita um marcador %d.");
            return;
          }
        } else if (*cursor != '%') {
          fail("printf aceita %d e %%.");
          return;
        }
      }
      ++cursor;
    }
    if (*cursor != '"') {
      fail("Texto sem aspas de fechamento.");
      return;
    }
    const char* end = cursor++;
    int value = 0;
    if (conversions) {
      expect(',', "Informe o valor de %d.");
      value = evaluate(execute);
    }
    expect(')', "Esperado ')' na chamada.");
    expect(';', "Esperado ';' apos a chamada.");
    if (error || (!execute && !compiler)) {
      return;
    }

    while (start < end) {
      char character = *start++;
      if (character == '\\') {
        character = *start++;
        print(character == 'n' ? '\n' : character);
      } else if (formatted && character == '%') {
        if (*start++ == 'd') {
          if (compiler) {
            compiler->emit(ByteOp::print_signed);
          } else {
            print_number(terminal, value);
          }
        } else {
          print('%');
        }
      } else {
        print(character);
      }
    }
    if (!formatted) {
      print('\n');
    }
  }

  void print(char character) {
    if (compiler) {
      compiler->emit(ByteOp::character, static_cast<uint8_t>(character));
    } else {
      terminal.put_char(character);
    }
  }

  void emit(ByteOp op) {
    if (compiler) {
      compiler->emit(op);
    }
  }

  void stream_character(char character) {
    if (character == '\t') {
      for (unsigned int i = 0; i < 4; ++i) {
        print(' ');
      }
    } else if (character == '\n' || (character >= ' ' && character <= '~')) {
      print(character);
    }
  }

  void stream(bool execute) {
    if (!token("<<")) {
      fail("Use std::cout << valor.");
      return;
    }
    do {
      skip();
      if (*cursor == '"') {
        const auto text = literal();
        if (!error && (execute || compiler)) {
          for (unsigned int i = 0; i < text.size; ++i) {
            char character = text.data[i];
            if (character == '\\') {
              character = text.data[++i];
              if (character == 'n') character = '\n';
              if (character == 't') character = '\t';
              if (character == 'r') character = '\r';
            }
            stream_character(character);
          }
        }
      } else if (std_word("endl")) {
        if (execute || compiler) {
          print('\n');
        }
      } else if (take('\'')) {
        const int character = character_literal();
        if (!error && (execute || compiler)) {
          stream_character(static_cast<char>(character));
        }
      } else {
        const int value = evaluate(execute);
        if (compiler) {
          compiler->emit(ByteOp::print_signed);
        } else if (execute && !error) {
          print_number(terminal, value);
        }
      }
    } while (!error && token("<<"));
    expect(';', "Esperado ';' apos std::cout.");
  }

  void block(bool execute) {
    expect('{', "Esperado '{'.");
    while (!error && !take('}')) {
      statement(execute && !returned && !pending_exception);
    }
  }

  void try_statement(bool execute) {
    const unsigned int handler = compiler ? compiler->branch(ByteOp::try_begin) : 0;
    block(execute);
    if (error) {
      return;
    }
    if (!word("catch")) {
      fail("Esperado catch apos try.");
      return;
    }
    expect('(', "Esperado '(' apos catch.");
    const unsigned int previous_count = variable_count;
    const bool catch_all = token("...");
    bool binds_value = false;
    Name identifier{};
    if (!catch_all) {
      if (!word("int")) {
        fail("Use catch (int nome) ou catch (...).");
        return;
      }
      skip();
      if (*cursor != ')') {
        identifier = name();
        if (variable_count == variable_limit || variable(identifier) >= 0) {
          fail("Variavel de catch duplicada ou limite atingido.");
          return;
        }
        binds_value = true;
      }
    }
    expect(')', "Esperado ')' apos catch.");
    if (error) {
      return;
    }

    unsigned int after = 0;
    if (compiler) {
      compiler->emit(ByteOp::try_end);
      after = compiler->branch(ByteOp::jump);
      compiler->patch(handler, compiler->position());
      if (binds_value) {
        compiler->emit(ByteOp::store, variable_count);
      } else {
        compiler->emit(ByteOp::drop);
      }
    }
    if (binds_value) {
      variables[variable_count++] = {identifier, thrown_value, false, false};
    }
    const bool caught = execute && pending_exception;
    if (caught) {
      pending_exception = false;
    }
    block(caught);
    variable_count = previous_count;
    if (compiler) {
      compiler->patch(after, compiler->position());
    }
  }

  bool tick() {
    if (++steps > step_limit) {
      fail("Limite de execucao atingido.");
      return false;
    }
    return true;
  }

  void statement(bool execute) {
    if (execute && !tick()) {
      return;
    }
    if (cpp && word("try")) {
      try_statement(execute);
    } else if (cpp && word("throw")) {
      const int value = evaluate(execute);
      expect(';', "Esperado ';' apos throw.");
      emit(ByteOp::raise);
      if (execute && !error) {
        thrown_value = value;
        pending_exception = true;
      }
    } else if (word("if")) {
      expect('(', "Esperado '(' apos if.");
      const int condition = evaluate(execute);
      expect(')', "Esperado ')' apos if.");
      const unsigned int false_branch = compiler ? compiler->branch(ByteOp::zero) : 0;
      block(execute && condition != 0);
      if (!error && word("else")) {
        const unsigned int end_branch = compiler ? compiler->branch(ByteOp::jump) : 0;
        if (compiler) {
          compiler->patch(false_branch, compiler->position());
        }
        block(execute && condition == 0);
        if (compiler) {
          compiler->patch(end_branch, compiler->position());
        }
      } else if (compiler) {
        compiler->patch(false_branch, compiler->position());
      }
    } else if (word("while")) {
      const char* condition_start = cursor;
      const unsigned int loop_start = compiler ? compiler->position() : 0;
      do {
        cursor = condition_start;
        expect('(', "Esperado '(' apos while.");
        const int condition = evaluate(execute);
        expect(')', "Esperado ')' apos while.");
        const bool iterate = !error && execute && condition != 0;
        if (iterate && !tick()) {
          return;
        }
        const unsigned int end_branch = compiler ? compiler->branch(ByteOp::zero) : 0;
        block(iterate);
        if (compiler) {
          const unsigned int repeat = compiler->branch(ByteOp::jump);
          compiler->patch(repeat, loop_start);
          compiler->patch(end_branch, compiler->position());
        }
        if (!iterate) {
          break;
        }
      } while (!error && !returned && !pending_exception);
    } else if (word("return")) {
      evaluate(execute);
      expect(';', "Esperado ';' apos return.");
      emit(ByteOp::drop);
      emit(ByteOp::stop);
      if (execute) {
        returned = true;
      }
    } else if (std_word("cout")) {
      stream(execute);
    } else if (word("printf") || std_word("printf")) {
      output(true, execute);
    } else if (word("puts") || std_word("puts")) {
      output(false, execute);
    } else {
      const bool qualified = std_prefix();
      const Name identifier = name();
      if (take('(')) {
        evaluating = execute;
        function(identifier, qualified);
        evaluating = false;
        expect(';', "Esperado ';' apos a chamada.");
        emit(ByteOp::drop);
        return;
      }
      const int index = qualified ? -1 : variable(identifier);
      if (index < 0) {
        fail("Variavel ou funcao desconhecida.");
        return;
      }
      if (variables[index].immutable) {
        fail("Variavel const nao pode ser alterada.");
        return;
      }
      expect('=', "Esperado '=' na atribuicao.");
      int value = evaluate(execute);
      if (variables[index].boolean) {
        value = boolean_value(value);
      }
      expect(';', "Esperado ';' apos a atribuicao.");
      if (compiler) {
        compiler->emit(ByteOp::store, index);
      } else if (execute && !error) {
        variables[index].value = value;
      }
    }
  }

  void parse(const char* source, bool execute) {
    cursor = source;
    variable_count = 0;
    steps = 0;
    returned = false;
    pending_exception = false;
    thrown_value = 0;
    library.reset();
    while (!error && take('#')) {
      if (!word("include") || !take('<')) {
        fail("Use #include <cabecalho.h>.");
        return;
      }
      const char* start = cursor;
      while (*cursor != '\0' && *cursor != '\n' && *cursor != '>') {
        ++cursor;
      }
      if (*cursor != '>') {
        fail("Esperado '>' apos o cabecalho.");
        return;
      }
      const CLibrary::Text header{start, static_cast<unsigned int>(cursor++ - start)};
      bool supported = cpp && CppLibrary::supports(header);
      for (const auto& library_header : CLibrary::headers) {
        if (CLibrary::matches(library_header.name, header)) {
          supported = true;
          break;
        }
      }
      if (!supported) {
        fail(cpp ? "Cabecalho indisponivel. Consulte cpplib." : "Cabecalho indisponivel. Consulte clib.");
        return;
      }
    }
    if (!word("int") || !word("main") || !take('(')) {
      fail("Use int main(void) ou int main().");
      return;
    }
    word("void");
    expect(')', "Esperado ')' em main.");
    expect('{', "Esperado '{' em main.");
    while (!error) {
      const bool immutable = cpp && word("const");
      const bool boolean = cpp && word("bool");
      if (!boolean && !word("int") && !word("int32_t") && !std_word("int32_t")) {
        if (immutable) {
          fail("Tipo esperado apos const.");
        }
        break;
      }
      declaration(execute, immutable, boolean);
    }
    while (!error && !take('}')) {
      statement(execute && !returned && !pending_exception);
    }
    skip();
    if (*cursor != '\0') {
      fail("Texto inesperado apos main.");
    }
  }

  void report(const char* source) {
    int line = 1;
    for (const char* at = source; at < error_at; ++at) {
      if (*at == '\n') {
        ++line;
      }
    }
    terminal.printf(cpp ? "\nC++, linha " : "\nC, linha ");
    print_number(terminal, line);
    terminal.printf(": ");
    terminal.printf(error);
    terminal.printf("\n");
  }

public:
  explicit CProgram(GJTecOS& terminal, bool cpp = false, FileSystem* filesystem = nullptr)
      : terminal(terminal), cpp(cpp), library(filesystem) {}

  void run(const char* source) {
    parse(source, false);
    if (!error) {
      parse(source, true);
    }
    library.close_graphics();
    if (error) {
      report(source);
    } else if (pending_exception) {
      terminal.printf("\nExcecao C++ nao capturada: ");
      print_number(terminal, thrown_value);
      terminal.put_char('\n');
    } else {
      terminal.put_char('\n');
    }
  }

  bool compile(const char* source, Bytecode& code) {
    compiler = &code;
    parse(source, false);
    compiler = nullptr;
    if (error) {
      report(source);
      return false;
    }
    code.emit(ByteOp::stop);
    return true;
  }

  static void show_library(GJTecOS& terminal, const char* header) {
    if (*header != '\0') {
      unsigned int length = 0;
      while (header[length] != '\0') {
        ++length;
      }
      if (!CLibrary::list(terminal, {header, length})) {
        terminal.printf("Biblioteca desconhecida. Use clib para ver os cabecalhos.\n");
      }
      return;
    }
    terminal.printf("C interpretado: int main(void) ou int main().\n");
    terminal.printf("Declare ate 16 variaveis int no inicio de main.\n");
    terminal.printf("Use atribuicao, +, -, *, /, %, !, comparacoes e parenteses.\n");
    terminal.printf("if, else e while usam blocos entre chaves. return encerra main.\n");
    terminal.printf("puts(\"Texto\"); imprime uma linha.\n");
    terminal.printf("printf(\"Valor: %d\\n\", valor); aceita um %d e %%.\n");
    terminal.printf("Cabecalhos internos (includes opcionais):\n");
    unsigned int displayed = 0;
    for (const auto& library_header : CLibrary::headers) {
      terminal.printf(library_header.name);
      terminal.printf(++displayed % 4 == 0 ? "\n" : "  ");
    }
    terminal.printf("\nUse clib <cabecalho.h> para ver as funcoes e constantes.\n");
    terminal.printf("Funcoes de texto recebem literais entre aspas.\n");
    terminal.printf("Exemplos: cexemplo biblioteca bibliotecas.c | cexemplo arquivos io.c\n");
    terminal.printf("Edite com editar ola.c, salve e execute com c ola.c.\n");
    terminal.printf("Compile com cc ola.c ola.gje. Execute com exec ola.gje.\n");
  }

  static const char* library_example() {
    return
        "#include <stdio.h>\n"
        "#include <stdlib.h>\n"
        "#include <string.h>\n"
        "#include <ctype.h>\n"
        "#include <gjmath.h>\n"
        "#include <stdbool.h>\n"
        "#include <assert.h>\n"
        "#include <stdint.h>\n"
        "#include <limits.h>\n"
        "int main(void) {\n"
        "  int32_t n = atoi(\" -42x\");\n"
        "  int len = strlen(\"a\\tb\");\n"
        "  int r = 0;\n"
        "  srand(17);\n"
        "  r = rand();\n"
        "  srand(17);\n"
        "  assert(r == rand());\n"
        "  assert(strncmp(\"abcd\", \"abce\", 3) == 0);\n"
        "  assert(strcmp(\"abc\", \"abd\") < 0);\n"
        "  assert(strnlen(\"abc\", 2) == 2);\n"
        "  assert(isxdigit('f') == true);\n"
        "  assert(INT_MAX == INT32_MAX);\n"
        "  printf(\"abs: %d\\n\", abs(n));\n"
        "  printf(\"strlen: %d\\n\", len);\n"
        "  printf(\"mdc: %d\\n\", igcd(84, 18));\n"
        "  printf(\"raiz: %d\\n\", isqrt(81));\n"
        "  putchar(toupper('a'));\n"
        "  putchar('\\n');\n"
        "  return 0;\n"
        "}\n";
  }

  static const char* files_example() {
    return
        "#include <gjfs.h>\n"
        "#include <gjbits.h>\n"
        "#include <gjtext.h>\n"
        "int main(void) {\n"
        "  file_write(\"saida-c.txt\", \"C: arquivo salvo\\n\");\n"
        "  file_append(\"saida-c.txt\", \"C: texto acrescentado\\n\");\n"
        "  file_print(\"saida-c.txt\");\n"
        "  printf(\"Bits: %d\\n\", bit_count(45));\n"
        "  printf(\"Busca: %d\\n\", text_find(\"abcde\", \"cd\"));\n"
        "  printf(\"Base 16: %d\\n\", text_parse(\"2a\", 16));\n"
        "  return 0;\n"
        "}\n";
  }

  static const char* memory_example() {
    return
        "#include <stdio.h>\n"
        "#include <gjmem.h>\n"
        "int main(void) {\n"
        "  int vetor = alloc_ints(2);\n"
        "  set_int(vetor, 0, 42);\n"
        "  resize_ints(vetor, 3);\n"
        "  printf(\"Valor: %d\\n\", get_int(vetor, 0));\n"
        "  printf(\"Resto: %d\\n\", get_int(vetor, 0) % 5);\n"
        "  free_ints(vetor);\n"
        "  return 0;\n"
        "}\n";
  }

  static const char* example(bool count) {
    return count
        ? "#include <stdio.h>\n"
          "int main(void) {\n"
          "  int n = 3;\n"
          "  while (n > 0) {\n"
          "    printf(\"%d\\n\", n);\n"
          "    n = n - 1;\n"
          "  }\n"
          "  return 0;\n"
          "}\n"
        : "#include <stdio.h>\n"
          "int main(void) {\n"
          "  puts(\"Ola, GJ-TEC-OS!\");\n"
          "  return 0;\n"
          "}\n";
  }
};

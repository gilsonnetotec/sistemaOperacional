#include "text_editor.hpp"
#include "assembly.hpp"
#include "c_program.hpp"
#include "console_input.hpp"
#include "external_fat.hpp"
#include "kernel_runtime.hpp"
#include "cpu_faults.hpp"
#include "network/network.hpp"

namespace {

constexpr char os_version[] = "2.0";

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

char* next_argument(char* word) {
  while (*word != '\0' && *word != ' ') {
    ++word;
  }
  if (*word != '\0') {
    *word++ = '\0';
  }
  while (*word == ' ') {
    ++word;
  }
  return word;
}

enum class Action { help, system_info, network_info, route_info, dns_lookup, netstat, ping, web, clear, reboot, shutdown, list, pwd, cd, mkdir, read, write, touch, rm, edit, assembly, assembly_library, assembly_example, c, c_library, c_example, compile_c, compile_asm, run_executable, history, external_list, external_read, cpp, compile_cpp, cpp_library, cpp_example, runtime, graphics_example, copy_entry, move_entry };

struct Command {
  const char* name;
  Action action;
  const char* syntax;
  const char* description;
  unsigned int arguments;
  bool optional = false;
  PathArgument paths[2]{};
  bool whole_argument = false;
};

constexpr Command commands[] = {
  {"ajuda", Action::help, "ajuda", "Lista comandos e atalhos", 0},
  {"sistema", Action::system_info, "sistema", "Exibe informacoes do sistema operacional", 0},
  {"rede", Action::network_info, "rede", "Exibe interface, endereco e firewall; tenta DHCP se necessario", 0},
  {"ifconfig", Action::network_info, "ifconfig", "Alias de rede: mostra interface, enderecos e firewall", 0},
  {"route", Action::route_info, "route", "Exibe as rotas IPv4 conectada e padrao", 0},
  {"nslookup", Action::dns_lookup, "nslookup <host>", "Consulta DNS e mostra o endereco IPv4", 1},
  {"netstat", Action::netstat, "netstat", "Lista conexoes TCP e descartes do firewall", 0},
  {"ping", Action::ping, "ping <host>", "Resolve o host e envia ICMP echo", 1},
  {"web", Action::web, "web <url>", "Busca HTTP/HTTPS seguro em portas 80/443", 1, false, {}, true},
  {"limpar", Action::clear, "limpar", "Limpa a tela", 0},
  {"reiniciar", Action::reboot, "reiniciar", "Reinicia o sistema", 0},
  {"desligar", Action::shutdown, "desligar", "Desliga a maquina virtual", 0},
  {"ls", Action::list, "ls", "Lista o diretorio atual", 0},
  {"pwd", Action::pwd, "pwd", "Exibe o caminho atual", 0},
  {"cd", Action::cd, "cd <nome|..|/>", "Muda de pasta", 1, false, {PathArgument::directory}},
  {"mkdir", Action::mkdir, "mkdir <nome>", "Cria uma pasta", 1},
  {"ler", Action::read, "ler <nome>", "Le um arquivo de texto", 1, false, {PathArgument::file}},
  {"touch", Action::touch, "touch <nome>", "Cria arquivo vazio", 1, false, {PathArgument::file}},
  {"escrever", Action::write, "escrever <nome> <texto>", "Cria ou sobrescreve um arquivo", 2, false, {PathArgument::file}},
  {"editar", Action::edit, "editar <nome>", "Edita texto (ate 1023 caracteres)", 1, false, {PathArgument::file}},
  {"rm", Action::rm, "rm <nome>", "Remove arquivo desta pasta", 1, false, {PathArgument::file}},
  {"asm", Action::assembly, "asm <nome>", "Interpreta Assembly", 1, false, {PathArgument::file}},
  {"asmlib", Action::assembly_library, "asmlib [cabecalho.h]", "Bibliotecas ASM", 1, true},
  {"asmexemplo", Action::assembly_example, "asmexemplo <tipo> <nome>", "Exemplo ASM", 2},
  {"c", Action::c, "c <nome>", "Interpreta C", 1, false, {PathArgument::file}},
  {"clib", Action::c_library, "clib [cabecalho.h]", "Lista as bibliotecas C", 1, true},
  {"cexemplo", Action::c_example, "cexemplo <tipo> <nome>", "Salva um exemplo C", 2},
  {"cc", Action::compile_c, "cc <fonte> <saida.gje>", "Compila C", 2, false, {PathArgument::file, PathArgument::file}},
  {"as", Action::compile_asm, "as <fonte> <saida.gje>", "Compila Assembly", 2, false, {PathArgument::file, PathArgument::file}},
  {"exec", Action::run_executable, "exec <arquivo.gje>", "Roda um executavel", 1, false, {PathArgument::file}},
  {"history", Action::history, "history", "Lista as ultimas entradas", 0},
  {"extls", Action::external_list, "extls [caminho]", "Lista pasta externa", 1, true, {}, true},
  {"extler", Action::external_read, "extler <caminho>", "Le texto externo", 1, false, {}, true},
  {"cpp", Action::cpp, "cpp <fonte>", "Interpreta C++", 1, false, {PathArgument::file}},
  {"cxx", Action::compile_cpp, "cxx <fonte> <saida.gje>", "Compila C++", 2, false, {PathArgument::file, PathArgument::file}},
  {"cpplib", Action::cpp_library, "cpplib [cabecalho]", "Lista bibliotecas C++", 1, true},
  {"cppexemplo", Action::cpp_example, "cppexemplo <nome>", "Salva exemplo C++", 1},
  {"runtime", Action::runtime, "runtime", "Testa heap e excecoes", 0},
  {"gfxdemo", Action::graphics_example, "gfxdemo <c|cpp|asm> <nome>", "Salva demo grafica", 2},
  {"cp", Action::copy_entry, "cp <origem> <alvo>", "Copia arq/pasta", 2, false, {PathArgument::entry, PathArgument::entry}},
  {"mv", Action::move_entry, "mv <origem> <alvo>", "Move arq/pasta", 2, false, {PathArgument::entry, PathArgument::entry}},
};

unsigned int text_length(const char* text) {
  unsigned int length = 0;
  while (text[length] != '\0') {
    ++length;
  }
  return length;
}

void print_unsigned(GJTecOS& terminal, unsigned int value) {
  char digits[10];
  unsigned int length = 0;
  do {
    digits[length++] = static_cast<char>('0' + value % 10);
    value /= 10;
  } while (value != 0);
  while (length > 0) {
    terminal.put_char(digits[--length]);
  }
}

bool executable_name(const char* name) {
  const unsigned int length = text_length(name);
  return length > 4 && equals(name + length - 4, ".gje") &&
         length < FileSystem::name_capacity;
}

void run_executable(GJTecOS& terminal, FileSystem& fs, const char* name) {
  char program[FileSystem::text_capacity];
  const char* error = fs.read_program(name, program);
  terminal.printf(*error != '\0' ? error : Bytecode::execute(terminal, fs, program));
}

void run_startup_programs(GJTecOS& terminal, FileSystem& fs) {
  constexpr char directory[] = "inicializacao";
  if (!fs.directory_exists(directory)) {
    const char* error = fs.make_directory(directory);
    if (*error != '\0') {
      terminal.printf("Pasta de inicializacao: ");
      terminal.printf(error);
      return;
    }
  }
  fs.change_directory(directory);

  char hardware_program[16];
  Bytecode hardware(hardware_program, sizeof(hardware_program));
  hardware.emit(ByteOp::hardware_info);
  hardware.emit(ByteOp::stop);
  terminal.printf(fs.install_default_program("hardware.gje", hardware_program));

  // Programs can modify this directory, so collect the names before running them.
  char names[FileSystem::max_entries][FileSystem::name_capacity];
  unsigned int count = 0;
  fs.visit_current_directory([&](const char* name, bool is_directory) {
    if (!is_directory && executable_name(name)) {
      const unsigned int length = text_length(name);
      for (unsigned int i = 0; i <= length; ++i) {
        names[count][i] = name[i];
      }
      ++count;
    }
  });
  for (unsigned int i = 0; i < count; ++i) {
    terminal.printf("Inicializando ");
    terminal.printf(names[i]);
    terminal.printf("\n");
    run_executable(terminal, fs, names[i]);
  }
  fs.change_directory("/");
}

void show_boot_menu(GJTecOS& terminal) {
  for (;;) {
    terminal.clear_screen();
    terminal.printf("GJ-TEC-OS ");
    terminal.printf(os_version);
    terminal.printf("\n\n");
    terminal.printf("1. Usar o sistema\n");
    terminal.printf("2. Instalar (indisponivel nesta versao)\n");
    terminal.printf("Enter: usar | Digite 1 ou 2\n");

    const int key = terminal.read_key(false);
    if (key == '\n' || key == '1') {
      terminal.clear_screen();
      return;
    }
    if (key == '2') {
      terminal.printf("\nO instalador ainda nao esta disponivel.\n");
      terminal.printf("Nenhum dado foi alterado.\n");
      terminal.printf("Enter ou Esc volta ao menu.\n");
      for (;;) {
        const int response = terminal.read_key(false);
        if (response == '\n' || response == GJTecOS::Escape) {
          break;
        }
      }
    }
  }
}

void show_system_info(GJTecOS& terminal) {
  terminal.printf("Sistema operacional: GJ-TEC-OS\n");
  terminal.printf("Versao: ");
  terminal.printf(os_version);
  terminal.printf("\n");
  terminal.printf("Arquitetura: x86-64\n");
  terminal.printf("Descricao: sistema operacional experimental com console interativo.\n");
  terminal.printf("Recursos: arquivos, C/C++, Assembly, executaveis GJE e demos graficas.\n");
  terminal.printf("Rede QEMU NAT: DHCP automatico; DNS, ICMP, HTTP/HTTPS com firewall.\n");
  terminal.printf("Diagnostico de rede: ifconfig, route, nslookup e netstat.\n");
}

void show_help(GJTecOS& terminal) {
  constexpr unsigned int commands_per_page = 16;
  constexpr unsigned int command_count = sizeof(commands) / sizeof(commands[0]);
  constexpr unsigned int page_count =
      (command_count + commands_per_page - 1) / commands_per_page;
  unsigned int page = 0;

  for (;;) {
    terminal.clear_screen();
    if (page == 0) {
      terminal.printf("GJ-TEC-OS | versao ");
      terminal.printf(os_version);
      terminal.printf(" | x86-64\n");
      terminal.printf("Sistema experimental: console, arquivos, C/C++, Assembly e programas GJE.\n");
    } else {
      terminal.printf("GJ-TEC-OS | x86-64\n");
    }
    terminal.printf("COMANDOS DISPONIVEIS - pagina ");
    print_unsigned(terminal, page + 1);
    terminal.put_char('/');
    print_unsigned(terminal, page_count);
    terminal.put_char('\n');

    const unsigned int first = page * commands_per_page;
    const unsigned int end = first + commands_per_page < command_count
        ? first + commands_per_page
        : command_count;
    for (unsigned int i = first; i < end; ++i) {
      terminal.printf(commands[i].syntax);
      terminal.printf(" - ");
      terminal.printf(commands[i].description);
      terminal.put_char('\n');
    }

    if (page + 1 == page_count) {
      terminal.printf("ENTRADA: uma linha so com digitos e recebida como numero.\n");
      terminal.printf("ATALHOS: Enter executa | Backspace apaga | Esc reinicia no prompt\n");
      terminal.printf("Setas cima/baixo: historico | Tab: completa comandos, arquivos e pastas\n");
      terminal.printf("Editor: setas, Ctrl+S salva, Ctrl+Q/Esc sai | Leitura externa: Enter/Esc\n");
    }
    terminal.printf("\nCima/baixo: navegar | Enter: avancar (ultima pagina: sair)\n");
    terminal.printf("Esc: sair da ajuda\n");

    const int key = terminal.read_key(false);
    if (key == GJTecOS::Escape) {
      return;
    }
    if (key == GJTecOS::Up && page > 0) {
      --page;
    } else if (key == GJTecOS::Down || key == '\n') {
      if (page + 1 == page_count) {
        return;
      }
      ++page;
    }
  }
}

void run_command(GJTecOS& terminal, FileSystem& fs, const ConsoleInput& console,
                 const Command& command, const char* name, const char* text) {
  if ((command.arguments == 0 && *name != '\0') ||
      (command.arguments == 1 && ((!command.optional && *name == '\0') || *text != '\0')) ||
      (command.arguments == 2 && (*name == '\0' || *text == '\0'))) {
    terminal.printf("Uso: ");
    terminal.printf(command.syntax);
    terminal.printf("\n");
    return;
  }

  switch (command.action) {
    case Action::runtime: show_runtime(terminal); break;
    case Action::help: show_help(terminal); break;
    case Action::system_info: show_system_info(terminal); break;
    case Action::network_info:
      Network::initialize(terminal);
      Network::print_info(terminal);
      break;
    case Action::route_info:
      Network::initialize(terminal);
      Network::print_routes(terminal);
      break;
    case Action::dns_lookup:
      Network::initialize(terminal);
      Network::lookup_host(terminal, name);
      break;
    case Action::netstat:
      Network::initialize(terminal);
      Network::print_netstat(terminal);
      break;
    case Action::ping:
      Network::initialize(terminal);
      Network::ping(terminal, name);
      break;
    case Action::web:
      Network::initialize(terminal);
      Network::web(terminal, name);
      break;
    case Action::history: console.print_history(); break;
    case Action::external_list:
    case Action::external_read: {
      ExternalFat external;
      const char* error = external.mount();
      if (*error != '\0') {
        terminal.printf(error);
      } else if (command.action == Action::external_list) {
        external.list(terminal, name);
      } else {
        external.show_file(terminal, name);
      }
      break;
    }
    case Action::clear: terminal.clear_screen(); break;
    case Action::reboot:
      terminal.printf("Reiniciando o sistema...\n");
      terminal.reboot_system();
      break;
    case Action::shutdown:
      terminal.printf("Desligando o sistema...\n");
      terminal.shutdown_system();
    case Action::list: fs.list(terminal); break;
    case Action::pwd: fs.pwd(terminal); break;
    case Action::cd: terminal.printf(fs.change_directory(name)); break;
    case Action::mkdir: terminal.printf(fs.make_directory(name)); break;
    case Action::copy_entry:
    case Action::move_entry: {
      const bool move = command.action == Action::move_entry;
      const char* error = fs.transfer(name, text, move);
      terminal.printf(*error ? error : (move ? "Movido.\n" : "Copiado.\n"));
      break;
    }
    case Action::read: fs.read(terminal, name); break;
    case Action::edit: TextEditor(terminal, fs).run(name); break;
    case Action::assembly_library: AssemblyProgram::show_library(terminal, name); break;
    case Action::c_library: CProgram::show_library(terminal, name); break;
    case Action::cpp_library:
      CppLibrary::show(terminal, {name, text_length(name)});
      break;
    case Action::run_executable: run_executable(terminal, fs, name); break;
    case Action::cpp:
    case Action::c:
    case Action::assembly: {
      char source[FileSystem::text_capacity];
      const char* error = fs.read_program(name, source);
      if (*error != '\0') {
        terminal.printf(error);
      } else if (command.action == Action::c || command.action == Action::cpp) {
        CProgram(terminal, command.action == Action::cpp, &fs).run(source);
      } else {
        AssemblyProgram(terminal, &fs).run(source);
      }
      break;
    }
    case Action::compile_cpp:
    case Action::compile_c:
    case Action::compile_asm: {
      if (!executable_name(text) || equals(name, text)) {
        terminal.printf("Informe um nome de saida diferente do fonte com extensao .gje.\n");
        break;
      }
      char source[FileSystem::text_capacity];
      const char* error = fs.read_program(name, source);
      if (*error != '\0') {
        terminal.printf(error);
        break;
      }
      char output[FileSystem::text_capacity];
      Bytecode code(output, sizeof(output));
      const bool compiled = command.action == Action::compile_asm
          ? AssemblyProgram(terminal).compile(source, code)
          : CProgram(terminal, command.action == Action::compile_cpp).compile(source, code);
      if (!compiled) {
        break;
      }
      if (!code.good()) {
        terminal.printf("Executavel excede o limite de 1023 bytes.\n");
        break;
      }
      error = fs.write(text, output);
      if (*error != '\0') {
        terminal.printf(error);
      } else {
        terminal.printf("Executavel salvo em ");
        fs.print_file_path(terminal, text);
      }
      break;
    }
    case Action::assembly_example:
    case Action::c_example:
    case Action::cpp_example:
    case Action::graphics_example: {
      const char* program = nullptr;
      if (command.action == Action::graphics_example) {
        program = Graphics::example(name);
        if (!program) {
          terminal.printf("Exemplos graficos disponiveis: c, cpp e asm.\n");
          break;
        }
      } else if (command.action == Action::cpp_example) {
        program = CppLibrary::example();
        text = name;
      } else if (command.action == Action::assembly_example) {
        program = AssemblyProgram::example(name);
      } else if (equals(name, "biblioteca")) {
        program = CProgram::library_example();
      } else if (equals(name, "memoria")) {
        program = CProgram::memory_example();
      } else if (equals(name, "arquivos")) {
        program = CProgram::files_example();
      } else if (equals(name, "ola") || equals(name, "contagem")) {
        program = CProgram::example(equals(name, "contagem"));
      }
      if (!program) {
        terminal.printf(command.action == Action::c_example
                            ? "Exemplos C: ola, contagem, biblioteca, memoria e arquivos.\n"
                            : "Exemplos Assembly: contagem, letras, memoria e arquivos.\n");
        break;
      }
      const char* error = fs.save_example(text, program);
      if (*error != '\0') {
        terminal.printf(error);
      } else {
        terminal.printf("Exemplo salvo em ");
        fs.print_file_path(terminal, text);
      }
      break;
    }
    case Action::rm: {
      const char* error = fs.remove_file(name);
      terminal.printf(*error == '\0' ? "Arquivo removido.\n" : error);
      break;
    }
    case Action::touch:
    case Action::write: {
      const char* error = command.action == Action::touch ? fs.touch(name) : fs.write(name, text);
      if (*error != '\0') {
        terminal.printf(error);
      } else {
        terminal.printf(command.action == Action::touch ? "Arquivo disponivel em " : "Arquivo salvo em ");
        fs.print_file_path(terminal, name);
      }
      break;
    }
  }
}

} // namespace

static_assert(sizeof(void*) == 8, "O kernel requer compilacao em 64 bits.");

extern "C" void kmain(void* multiboot_info, unsigned int multiboot_magic) {
  HardwareInfo::read_boot_memory(multiboot_info, multiboot_magic);
  install_cpu_fault_handlers();
  runtime_init();
  GJTecOS terminal;
  show_boot_menu(terminal);
  FileSystem fs;
  ConsoleInput console(terminal, fs);
  char line[ConsoleInput::line_capacity];

  terminal.printf("GJ OS SISTEMA\n");
  terminal.printf(fs.has_disk() ? "Disco persistente conectado.\n"
                                : "Disco indisponivel. Inicie com ./iniciar.sh para salvar arquivos.\n");
  Network::initialize(terminal);
  run_startup_programs(terminal, fs);
  const char* games_error = fs.directory_exists("jogos") ? "" : fs.make_directory("jogos");
  if (*games_error == '\0') {
    fs.change_directory("jogos");
    char game_program[16];
    Bytecode game(game_program, sizeof(game_program));
    game.emit(ByteOp::station_game);
    game.emit(ByteOp::stop);
    games_error = fs.install_default_program("estacao.gje", game_program);
    fs.change_directory("/");
  }
  if (*games_error != '\0') {
    terminal.printf("Pasta jogos: ");
    terminal.printf(games_error);
  }
  terminal.printf("Digite ajuda para listar os comandos ou ESC para reiniciar.\n");

  for (;;) {
    console.read_line(line, commands);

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
    console.remember(input);
    if (is_number(input)) {
      terminal.printf("Numero recebido: ");
      terminal.printf(input);
      terminal.printf("\n");
      continue;
    }

    char* name = next_argument(input);
    const Command* match = nullptr;
    for (const Command& command : commands) {
      if (equals(input, command.name)) {
        match = &command;
        break;
      }
    }
    if (match) {
      char* content = match->whole_argument ? name + text_length(name) : next_argument(name);
      run_command(terminal, fs, console, *match, name, content);
    } else {
      terminal.printf("Comando desconhecido. Digite ajuda.\n");
    }
  }
}

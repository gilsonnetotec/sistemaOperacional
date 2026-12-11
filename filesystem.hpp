#pragma once

#include "kernel.hpp"

class FileSystem {
  static constexpr unsigned int max_entries = 32;
  static constexpr unsigned int name_capacity = 24;
  static constexpr unsigned int text_capacity = 64;

  struct Entry {
    int parent;
    bool directory;
    char name[name_capacity];
    char text[text_capacity];
  };

  Entry entries[max_entries]{};
  unsigned int count = 0;
  int current = 0;

  static bool copy(char* destination, unsigned int capacity, const char* source) {
    unsigned int length = 0;
    while (source[length] != '\0') {
      if (++length == capacity) {
        return false;
      }
    }
    for (unsigned int i = 0; i <= length; ++i) {
      destination[i] = source[i];
    }
    return true;
  }

  int find(const char* name) const {
    for (unsigned int i = 1; i < count; ++i) {
      if (entries[i].parent != current) {
        continue;
      }
      unsigned int n = 0;
      while (name[n] != '\0' && name[n] == entries[i].name[n]) {
        ++n;
      }
      if (name[n] == entries[i].name[n]) {
        return i;
      }
    }
    return -1;
  }

  void print_path(GJTecOS& terminal, int index) const {
    if (entries[index].parent >= 0) {
      print_path(terminal, entries[index].parent);
    }
    terminal.printf("/");
    terminal.printf(entries[index].name);
  }

  const char* add(const char* name, bool directory, const char* text) {
    if (count == max_entries) {
      return "Diretorio virtual cheio.\n";
    }
    Entry& entry = entries[count];
    if (!copy(entry.name, name_capacity, name)) {
      return "Nome longo demais (maximo de 23 caracteres).\n";
    }
    if (!copy(entry.text, text_capacity, text)) {
      return "Texto longo demais.\n";
    }
    entry.parent = current;
    entry.directory = directory;
    ++count;
    return "";
  }

  static bool valid_name(const char* name) {
    if (*name == '\0' || *name == '.') {
      return false;
    }
    for (; *name != '\0'; ++name) {
      if (*name == '/' || *name == ' ') {
        return false;
      }
    }
    return true;
  }

public:
  FileSystem() {
    add("raiz", true, "");
    entries[0].parent = -1;
    add("arquivos", true, "");
    add("programas", true, "");
  }

  void pwd(GJTecOS& terminal) const {
    print_path(terminal, current);
    terminal.printf("\n");
  }

  void list(GJTecOS& terminal) const {
    bool empty = true;
    for (unsigned int i = 1; i < count; ++i) {
      if (entries[i].parent == current) {
        terminal.printf(entries[i].name);
        terminal.printf(entries[i].directory ? "/\n" : "\n");
        empty = false;
      }
    }
    if (empty) {
      terminal.printf("Diretorio vazio.\n");
    }
  }

  const char* change_directory(const char* name) {
    if (name[0] == '/' && name[1] == '\0') {
      current = 0;
      return "";
    }
    if (name[0] == '.' && name[1] == '.' && name[2] == '\0') {
      if (current != 0) {
        current = entries[current].parent;
      }
      return "";
    }
    const int index = find(name);
    if (index < 0 || !entries[index].directory) {
      return "Diretorio inexistente.\n";
    }
    current = index;
    return "";
  }

  const char* make_directory(const char* name) {
    if (!valid_name(name)) {
      return "Nome invalido.\n";
    }
    if (find(name) >= 0) {
      return "Ja existe uma entrada com esse nome.\n";
    }
    return add(name, true, "");
  }

  const char* write(const char* name, const char* text) {
    if (!valid_name(name)) {
      return "Nome invalido.\n";
    }
    const int index = find(name);
    if (index < 0) {
      return add(name, false, text);
    }
    if (entries[index].directory) {
      return "O nome pertence a um diretorio.\n";
    }
    return copy(entries[index].text, text_capacity, text) ? "" : "Texto longo demais.\n";
  }

  void read(GJTecOS& terminal, const char* name) const {
    const int index = find(name);
    if (index < 0 || entries[index].directory) {
      terminal.printf("Arquivo inexistente.\n");
      return;
    }
    terminal.printf(entries[index].text);
    terminal.printf("\n");
  }
};

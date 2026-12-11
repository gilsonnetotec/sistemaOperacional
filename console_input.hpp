#pragma once

#include "kernel.hpp"

class ConsoleInput {
public:
  static constexpr unsigned int line_capacity = 64;

private:
  static constexpr unsigned int history_capacity = 16;
  struct Line {
    char text[line_capacity];
  };

  GJTecOS& terminal;
  Line history[history_capacity]{};
  unsigned int oldest = 0;
  unsigned int count = 0;

  static unsigned int copy_line(char* destination, const char* source) {
    unsigned int i = 0;
    for (; source[i] != '\0'; ++i) {
      destination[i] = source[i];
    }
    destination[i] = '\0';
    return i;
  }

  static bool starts_with(const char* name, const char* prefix) {
    while (*prefix != '\0' && *prefix == *name) {
      ++name;
      ++prefix;
    }
    return *prefix == '\0';
  }

  const char* entry(unsigned int index) const {
    return history[(oldest + index) % history_capacity].text;
  }

  void replace_line(char* line, unsigned int& length, const char* replacement) {
    for (unsigned int i = 0; i < length; ++i) {
      terminal.put_char('\b');
    }
    length = copy_line(line, replacement);
    terminal.printf(line);
  }

  template<typename Command, unsigned int Size>
  void complete(char* line, unsigned int& length, const Command (&commands)[Size]) {
    for (unsigned int i = 0; i < length; ++i) {
      if (line[i] == ' ') {
        return;
      }
    }

    const Command* first = nullptr;
    unsigned int matches = 0;
    unsigned int common = 0;
    for (const Command& command : commands) {
      if (!starts_with(command.name, line)) {
        continue;
      }
      if (!first) {
        first = &command;
        while (command.name[common] != '\0') {
          ++common;
        }
      } else {
        unsigned int i = length;
        while (i < common && first->name[i] == command.name[i]) {
          ++i;
        }
        common = i;
      }
      ++matches;
    }
    if (matches == 0) {
      return;
    }
    if (matches == 1 || common > length) {
      while (length < common && length < line_capacity - 1) {
        const char next = first->name[length];
        line[length++] = next;
        terminal.put_char(next);
      }
      if (matches == 1 && first->arguments != 0 && length < line_capacity - 1) {
        line[length++] = ' ';
        terminal.put_char(' ');
      }
      line[length] = '\0';
      return;
    }

    terminal.put_char('\n');
    for (const Command& command : commands) {
      if (starts_with(command.name, line)) {
        terminal.printf(command.name);
        terminal.printf("  ");
      }
    }
    terminal.printf("\n> ");
    terminal.printf(line);
  }

public:
  explicit ConsoleInput(GJTecOS& terminal) : terminal(terminal) {}

  void remember(const char* line) {
    if (*line == '\0') {
      return;
    }
    const unsigned int slot = (oldest + count) % history_capacity;
    copy_line(history[slot].text, line);
    if (count == history_capacity) {
      oldest = (oldest + 1) % history_capacity;
    } else {
      ++count;
    }
  }

  void print_history() const {
    for (unsigned int i = 0; i < count; ++i) {
      terminal.printf(entry(i));
      terminal.put_char('\n');
    }
  }

  template<typename Command, unsigned int Size>
  void read_line(char (&line)[line_capacity], const Command (&commands)[Size]) {
    Line draft{};
    unsigned int selected = count;
    unsigned int length = 0;
    line[0] = '\0';
    terminal.printf("> ");
    for (;;) {
      const int key = terminal.read_key(false);
      switch (key) {
        case GJTecOS::Escape:
          terminal.printf("\nReiniciando o sistema...\n");
          terminal.reboot_system();
          break;
        case GJTecOS::Up:
          if (selected > 0) {
            if (selected == count) {
              copy_line(draft.text, line);
            }
            replace_line(line, length, entry(--selected));
          }
          break;
        case GJTecOS::Down:
          if (selected < count) {
            ++selected;
            replace_line(line, length, selected == count ? draft.text : entry(selected));
          }
          break;
        case '\t':
          complete(line, length, commands);
          break;
        case '\n':
          terminal.put_char('\n');
          return;
        case '\b':
          if (length > 0) {
            line[--length] = '\0';
            terminal.put_char('\b');
          }
          break;
        default:
          if (key >= ' ' && key <= '~' && length < line_capacity - 1) {
            line[length++] = static_cast<char>(key);
            line[length] = '\0';
            terminal.put_char(static_cast<char>(key));
          }
          break;
      }
    }
  }
};

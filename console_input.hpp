#pragma once

#include "filesystem.hpp"

enum class PathArgument { none, file, directory, entry };

class ConsoleInput {
public:
  static constexpr unsigned int line_capacity = 512;

private:
  static constexpr unsigned int history_capacity = 16;
  struct Line {
    char text[line_capacity];
  };

  GJTecOS& terminal;
  const FileSystem& filesystem;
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

  template<typename Collect>
  void complete_candidates(char* line, unsigned int& length, unsigned int start, Collect collect) {
    const char* prefix = line + start;
    const unsigned int prefix_length = length - start;
    const char* first = nullptr;
    bool trailing_space = false;
    unsigned int matches = 0;
    unsigned int common = 0;

    collect([&](const char* name, bool, bool append_space) {
      if (!starts_with(name, prefix)) {
        return;
      }
      if (!first) {
        first = name;
        trailing_space = append_space;
        while (name[common] != '\0') {
          ++common;
        }
      } else {
        unsigned int i = prefix_length;
        while (i < common && first[i] == name[i]) {
          ++i;
        }
        common = i;
      }
      ++matches;
    });
    if (matches == 0) {
      return;
    }
    if (matches == 1 || common > prefix_length) {
      for (unsigned int i = prefix_length; i < common && length < line_capacity - 1; ++i) {
        line[length++] = first[i];
        terminal.put_char(first[i]);
      }
      if (matches == 1 && trailing_space && length < line_capacity - 1) {
        line[length++] = ' ';
        terminal.put_char(' ');
      }
      line[length] = '\0';
      return;
    }

    terminal.put_char('\n');
    unsigned int column = 0;
    collect([&](const char* name, bool directory, bool) {
      if (!starts_with(name, prefix)) {
        return;
      }
      unsigned int width = directory ? 1 : 0;
      for (const char* character = name; *character != '\0'; ++character) {
        ++width;
      }
      if (column + width + 2 >= 80) {
        terminal.put_char('\n');
        column = 0;
      }
      terminal.printf(name);
      terminal.printf(directory ? "/  " : "  ");
      column += width + 2;
    });
    terminal.printf("\n> ");
    terminal.printf(line);
  }

  template<typename Command, unsigned int Size>
  void complete(char* line, unsigned int& length, const Command (&commands)[Size]) {
    unsigned int start = 0;
    while (line[start] == ' ') {
      ++start;
    }
    unsigned int end = start;
    while (line[end] != '\0' && line[end] != ' ') {
      ++end;
    }
    if (end == length) {
      complete_candidates(line, length, start, [&](auto visit) {
        for (const Command& command : commands) {
          visit(command.name, false, command.arguments != 0);
        }
      });
      return;
    }

    const Command* match = nullptr;
    for (const Command& command : commands) {
      unsigned int i = 0;
      while (start + i < end && command.name[i] == line[start + i]) {
        ++i;
      }
      if (start + i == end && command.name[i] == '\0') {
        match = &command;
        break;
      }
    }
    if (!match) {
      return;
    }

    unsigned int argument = 0;
    start = end;
    for (;;) {
      while (line[start] == ' ') {
        ++start;
      }
      end = start;
      while (line[end] != '\0' && line[end] != ' ') {
        ++end;
      }
      if (end == length) {
        break;
      }
      start = end;
      ++argument;
    }
    if (argument >= match->arguments || argument >= 2 ||
        match->paths[argument] == PathArgument::none) {
      return;
    }
    const bool directories = match->paths[argument] == PathArgument::directory;
    complete_candidates(line, length, start, [&](auto visit) {
      filesystem.visit_current_directory([&](const char* name, bool directory) {
        if (match->paths[argument] == PathArgument::entry || directory == directories) {
          visit(name, directory, argument + 1 < match->arguments);
        }
      });
    });
  }

public:
  ConsoleInput(GJTecOS& terminal, const FileSystem& filesystem)
      : terminal(terminal), filesystem(filesystem) {}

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

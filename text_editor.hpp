#pragma once

#include "filesystem.hpp"

class TextEditor {
  static constexpr int columns = 79;
  static constexpr int visible_rows = 22;

  struct Position {
    int row = 0;
    int column = 0;

    void advance(char character) {
      if (character == '\n' || ++column == columns) {
        ++row;
        column = 0;
      }
    }
  };

  GJTecOS& terminal;
  FileSystem& filesystem;
  char text[FileSystem::text_capacity];
  unsigned int cursor = 0;
  unsigned int length = 0;
  int first_row = 0;
  bool dirty = false;
  bool confirm_exit = false;

  Position position() const {
    Position result;
    for (unsigned int i = 0; i < cursor; ++i) {
      result.advance(text[i]);
    }
    return result;
  }

  void move_vertical(int rows) {
    const Position current = position();
    const int target = current.row + rows;
    Position cell;
    unsigned int closest = cursor;
    for (unsigned int i = 0; i <= length && cell.row <= target; ++i) {
      if (cell.row == target) {
        closest = i;
        if (cell.column >= current.column) {
          break;
        }
      }
      cell.advance(text[i]);
    }
    cursor = closest;
  }

  void draw(const char* name, const char* status) {
    const Position caret = position();
    if (caret.row < first_row) {
      first_row = caret.row;
    } else if (caret.row >= first_row + visible_rows) {
      first_row = caret.row - visible_rows + 1;
    }

    terminal.clear_screen();
    terminal.printf("Editor GJ-TEC-OS | ");
    terminal.printf(name);
    if (dirty) {
      terminal.printf(" *");
    }
    Position cell;
    for (unsigned int i = 0; i < length && cell.row < first_row + visible_rows; ++i) {
      if (cell.row >= first_row && text[i] != '\n') {
        terminal.set_cursor(cell.column, cell.row - first_row + 1);
        terminal.put_char(text[i]);
      }
      cell.advance(text[i]);
    }
    terminal.highlight_cursor(caret.column, caret.row - first_row + 1);
    terminal.set_cursor(0, 23);
    terminal.printf("Ctrl+S Salvar | Ctrl+Q ou Esc Sair | Setas Mover");
    terminal.set_cursor(0, 24);
    for (unsigned int i = 0; i < columns && status[i] != '\n' && status[i] != '\0'; ++i) {
      terminal.put_char(status[i]);
    }
  }

  void erase() {
    for (unsigned int i = cursor; i < length; ++i) {
      text[i] = text[i + 1];
    }
    --length;
    dirty = true;
  }

public:
  TextEditor(GJTecOS& terminal, FileSystem& filesystem)
      : terminal(terminal), filesystem(filesystem) {}

  void run(const char* name) {
    const char* status = filesystem.open_text(name, text);
    if (*status != '\0') {
      terminal.printf(status);
      return;
    }
    while (text[length] != '\0') {
      ++length;
    }

    for (;;) {
      draw(name, status);
      const int key = terminal.read_key(true);
      status = "";
      if (key == GJTecOS::Quit || key == GJTecOS::Escape) {
        if (!dirty || confirm_exit) {
          terminal.clear_screen();
          return;
        }
        confirm_exit = true;
        status = "Alteracoes pendentes. Pressione Esc ou Ctrl+Q novamente para descartar.";
        continue;
      }
      confirm_exit = false;

      switch (key) {
        case GJTecOS::Save:
          status = filesystem.write(name, text);
          if (*status == '\0') {
            dirty = false;
            status = "Arquivo salvo no disco.";
          }
          break;
        case GJTecOS::Left:
          if (cursor > 0) {
            --cursor;
          }
          break;
        case GJTecOS::Right:
          if (cursor < length) {
            ++cursor;
          }
          break;
        case GJTecOS::Up: move_vertical(-1); break;
        case GJTecOS::Down: move_vertical(1); break;
        case '\b':
          if (cursor > 0) {
            --cursor;
            erase();
          }
          break;
        case GJTecOS::Delete:
          if (cursor < length) {
            erase();
          }
          break;
        default:
          if (key == '\n' || (key >= ' ' && key <= '~')) {
            if (length == sizeof(text) - 1) {
              status = "Limite de 1023 caracteres atingido.";
              break;
            }
            for (unsigned int i = length + 1; i > cursor; --i) {
              text[i] = text[i - 1];
            }
            text[cursor++] = static_cast<char>(key);
            ++length;
            dirty = true;
          }
          break;
      }
    }
  }
};

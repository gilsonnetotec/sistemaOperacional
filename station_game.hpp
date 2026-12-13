#pragma once

#include "graphics.hpp"
#include "pc_speaker.hpp"
#include "station_monster.hpp"

// Estacao Zero, a first-person maze with a fixed simulation step.
class StationGame {
  static constexpr int tile = 256;
  static constexpr int ray_step = 12;
  static constexpr int unit = 4096;
  static constexpr int simulation_hz = 120;
  static constexpr int frame_hz = 60;
  static constexpr int column_width = 2;
  static constexpr int fall_duration = simulation_hz / 3;
  static constexpr unsigned int monster_count = 3;
  static constexpr int width = 10;
  static constexpr int height = 8;
  static constexpr int max_health = 8;
  static constexpr char map[height][width + 1] = {
    "##########",
    "#........#",
    "#.###.##.#",
    "#...#....#",
    "###.#.##.#",
    "#...#....#",
    "#.....#..#",
    "##########",
  };

  struct Direction { int x, y; };
  enum Key : unsigned int { none = 0, forward = 1, backward = 2, left = 4, right = 8, fire = 16, exit = 32 };

  struct Input {
    unsigned int ordinary = 0;
    unsigned int extended = 0;
    bool pressed_fire = false;
    bool escaped = false;
    bool prefix = false;
    unsigned int ignored = 0;

    void poll(GJTecOS& terminal) {
      for (int code = terminal.poll_key_scancode(); code >= 0; code = terminal.poll_key_scancode()) {
        if (ignored) {
          --ignored;
          continue;
        }
        if (code == 0xe1) {
          ignored = 5;
          prefix = false;
          continue;
        }
        if (code == 0xe0) {
          prefix = true;
          continue;
        }

        unsigned int key = 0;
        switch (code & 0x7f) {
          case 0x11: key = prefix ? none : forward; break;
          case 0x1f: key = prefix ? none : backward; break;
          case 0x1e: key = prefix ? none : left; break;
          case 0x20: key = prefix ? none : right; break;
          case 0x39: key = prefix ? none : fire; break;
          case 0x01: key = prefix ? none : exit; break;
          case 0x48: key = prefix ? forward : none; break;
          case 0x50: key = prefix ? backward : none; break;
          case 0x4b: key = prefix ? left : none; break;
          case 0x4d: key = prefix ? right : none; break;
        }
        unsigned int& keys = prefix ? extended : ordinary;
        prefix = false;
        if (code & 0x80) {
          keys &= ~key;
        } else {
          pressed_fire |= key == fire && !(keys & fire);
          escaped |= key == exit;
          keys |= key;
        }
      }
    }

    bool held(Key key) const { return (ordinary | extended) & key; }
  };
  struct Monster { int x, y; bool alive = true; };
  struct Hit { int depth; Monster* monster; };

  Monster monsters[monster_count] = {{4, 1}, {8, 3}, {2, 6}};
  int x = (tile + tile / 2) * unit;
  int y = (tile + tile / 2) * unit;
  int heading = 0;
  int walk_phase = 0;
  int recoil = 0;
  int reload = 0;
  int damage_delay = simulation_hz * 3 / 4;
  int sound_ticks = 0;
  bool shot_high_tone = false;
  int health = max_health;
  int remaining = monster_count;
  unsigned int animation_tick = 0;
  int attack_ticks[monster_count]{};
  int fall_ticks[monster_count]{};

  static bool wall(int px, int py) {
    return px < 0 || py < 0 || px >= width * tile || py >= height * tile ||
           map[py / tile][px / tile] == '#';
  }

  static uint64_t counter() {
    uint32_t low, high;
    asm volatile("rdtsc" : "=a"(low), "=d"(high) : : "memory");
    return (static_cast<uint64_t>(high) << 32) | low;
  }

  static uint64_t calibrate_counter() {
    constexpr unsigned int sample_hz = 50;
    PcSpeaker::program_channel(0xb0, PcSpeaker::pit_frequency / sample_hz);
    const uint64_t start = counter();
    PcSpeaker::write_port(0x61, PcSpeaker::read_control() | 1);
    for (unsigned int poll = 0; poll < 1000000; ++poll) {
      if (PcSpeaker::read_control() & PcSpeaker::channel_output) {
        const uint64_t elapsed = counter() - start;
        PcSpeaker::stop();
        return elapsed * sample_hz;
      }
    }
    PcSpeaker::stop();
    return 0;
  }

  Direction facing() const {
    return {Graphics::sine_q12(heading + 90), Graphics::sine_q12(heading)};
  }

  Hit cast(Direction direction, int offset, bool find_monsters = true) {
    const int dx = (direction.x - direction.y * offset / Graphics::width) * ray_step;
    const int dy = (direction.y + direction.x * offset / Graphics::width) * ray_step;
    int px_fixed = x;
    int py_fixed = y;
    for (int depth = ray_step;; depth += ray_step) {
      px_fixed += dx;
      py_fixed += dy;
      const int px = px_fixed / unit;
      const int py = py_fixed / unit;
      if (wall(px, py)) {
        return {depth, nullptr};
      }
      if (!find_monsters) {
        continue;
      }
      for (Monster& monster : monsters) {
        const int monster_dx = px - (monster.x * tile + tile / 2);
        const int monster_dy = py - (monster.y * tile + tile / 2);
        if (monster.alive && monster_dx >= -64 && monster_dx <= 64 &&
            monster_dy >= -64 && monster_dy <= 64) {
          return {depth, &monster};
        }
      }
    }
  }

  static void rectangle(Graphics& gfx, int x, int y, int w, int h, uint32_t color) {
    gfx.set_color(color);
    gfx.move(x, y);
    gfx.rectangle(w, h);
  }

  void draw_weapon(Graphics& gfx) const {
    const int sway = Graphics::sine_q12(walk_phase);
    const int center = Graphics::width / 2 + sway / 1024;
    const int top = 165 + (sway < 0 ? -sway : sway) / 1024 + recoil;
    rectangle(gfx, center - 24, top + 34, 48, 24, 0xb58969);
    rectangle(gfx, center - 18, top + 21, 36, 34, 0x17202b);
    rectangle(gfx, center - 13, top + 19, 26, 22, 0x64788b);
    rectangle(gfx, center - 9, top, 18, 28, 0x17202b);
    rectangle(gfx, center - 6, top + 3, 12, 23, 0x8b9fb0);
    rectangle(gfx, center - 4, top + 2, 8, 6, 0x222c36);
    rectangle(gfx, center - 12, top + 31, 24, 4, 0x4a8692);
    if (recoil > 5) {
      rectangle(gfx, center - 3, top - 19, 7, 21, 0xffed90);
      rectangle(gfx, center - 12, top - 12, 25, 6, 0xffa038);
      rectangle(gfx, center - 6, top - 11, 13, 6, 0xfff2bf);
    }
  }

  static void glyph(Graphics& gfx, int x, unsigned int pixels) {
    for (int row = 0; row < 5; ++row) {
      for (int col = 0; col < 3; ++col) {
        if (pixels & (1u << (14 - 3 * row - col))) {
          gfx.move(x + 2 * col, 8 + 2 * row);
          gfx.rectangle(2, 2);
        }
      }
    }
  }

  static void draw_fps(Graphics& gfx, unsigned int fps) {
    static constexpr unsigned int digits[] = {
      0b111101101101111, 0b010110010010111, 0b111001111100111, 0b111001111001111,
      0b101101111001001, 0b111100111001111, 0b111100111101111, 0b111001010010010,
      0b111101111101111, 0b111101111001111
    };
    rectangle(gfx, 263, 4, 53, 18, 0x171c32);
    gfx.set_color(0xe4eef2);
    glyph(gfx, 268, 0b111100110100100);
    glyph(gfx, 276, 0b111101111100100);
    glyph(gfx, 284, 0b111100111001111);
    if (fps > 99) {
      fps = 99;
    }
    glyph(gfx, 298, digits[fps / 10]);
    glyph(gfx, 306, digits[fps % 10]);
  }

  void draw_monsters(Graphics& gfx, Direction direction, const int* wall_depth) const {
    struct Sprite {
      unsigned int id;
      int depth;
      int center;
    };
    Sprite sprites[monster_count];
    unsigned int count = 0;
    for (unsigned int i = 0; i < monster_count; ++i) {
      const Monster& monster = monsters[i];
      if (!monster.alive && !fall_ticks[i]) {
        continue;
      }
      const int dx = monster.x * tile + tile / 2 - x / unit;
      const int dy = monster.y * tile + tile / 2 - y / unit;
      const int depth = (dx * direction.x + dy * direction.y) / unit;
      if (depth < 32) {
        continue;
      }
      const int side = (dy * direction.x - dx * direction.y) / unit;
      const int center = Graphics::width / 2 + side * Graphics::width / depth;

      unsigned int index = count++;
      while (index && sprites[index - 1].depth < depth) {
        sprites[index] = sprites[index - 1];
        --index;
      }
      sprites[index] = {i, depth, center};
    }

    for (unsigned int index = 0; index < count; ++index) {
      const Sprite& sprite = sprites[index];
      const int width = 160 * Graphics::width / sprite.depth;
      const int left = sprite.center - width / 2;
      const int right = left + width;
      if (right <= 0 || left >= Graphics::width) {
        continue;
      }

      const bool striking = attack_ticks[sprite.id] != 0;
      const int falling = fall_ticks[sprite.id];
      const unsigned int phase = (animation_tick / 18 + sprite.id) % 2;
      const auto& frame = striking && !falling ? StationMonster::attack : StationMonster::idle[phase];
      int height = (striking ? 199 : phase ? 178 : 185) * tile / sprite.depth;
      if (falling) {
        height = height * (fall_duration + 3 * falling) / (4 * fall_duration);
      }
      const int bottom = Graphics::height / 2 + 100 * tile / sprite.depth;
      const int top = bottom - height;
      const int first_x = left < 0 ? 0 : left;
      const int end_x = right < Graphics::width ? right : Graphics::width;
      for (int col = first_x; col < end_x; ++col) {
        if (sprite.depth >= wall_depth[col / column_width]) {
          continue;
        }
        const int texture_x = (col - left) * StationMonster::size / width;
        for (int row = 0; row < StationMonster::size;) {
          const int first_row = row;
          const char ink = frame[row++][texture_x];
          while (row < StationMonster::size && frame[row][texture_x] == ink) {
            ++row;
          }
          if (ink == ' ') {
            continue;
          }
          const int y0 = top + first_row * height / StationMonster::size;
          const int y1 = top + row * height / StationMonster::size;
          if (y0 < y1) {
            rectangle(gfx, col, y0, 1, y1 - y0, StationMonster::color(ink, striking, falling));
          }
        }
      }
    }
  }

  void draw(Graphics& gfx, unsigned int fps) {
    gfx.clear(0x171c32);
    gfx.set_color(0x33303c);
    gfx.move(0, Graphics::height / 2);
    gfx.rectangle(Graphics::width, Graphics::height / 2);
    const Direction direction = facing();
    int wall_depth[Graphics::width / column_width];
    for (int col = 0; col < Graphics::width; col += column_width) {
      const Hit hit = cast(direction, col + column_width / 2 - Graphics::width / 2, false);
      wall_depth[col / column_width] = hit.depth;
      int half = 100 * tile / hit.depth;
      if (half > Graphics::height / 2 - 1) {
        half = Graphics::height / 2 - 1;
      }
      const unsigned int shade = 180 * tile / (tile + hit.depth);
      gfx.set_color((shade / 3 << 16) | (shade << 8) | (shade + 28));
      gfx.move(col, Graphics::height / 2 - half);
      gfx.rectangle(column_width, 2 * half + 1);
    }
    draw_monsters(gfx, direction, wall_depth);
    draw_weapon(gfx);
    gfx.set_color(recoil ? 0xffce52 : 0xe4eef2);
    gfx.move(155, 120);
    gfx.line(165, 120);
    gfx.move(160, 115);
    gfx.line(160, 125);

    gfx.set_color(0x171c32);
    gfx.move(0, 218);
    gfx.rectangle(Graphics::width, 22);
    gfx.set_color(0x63df92);
    for (int i = 0; i < health; ++i) {
      gfx.move(10 + i * 14, 225);
      gfx.rectangle(11, 8);
    }
    gfx.set_color(0xff6028);
    for (int i = 0; i < remaining; ++i) {
      gfx.move(300 - i * 14, 225);
      gfx.rectangle(10, 8);
    }
    draw_fps(gfx, fps);
    gfx.present();
  }

  bool can_move(int fixed_x, int fixed_y) const {
    const int next_x = fixed_x / unit;
    const int next_y = fixed_y / unit;
    constexpr int radius = 44;
    if (wall(next_x - radius, next_y - radius) || wall(next_x + radius, next_y - radius) ||
        wall(next_x - radius, next_y + radius) || wall(next_x + radius, next_y + radius)) {
      return false;
    }
    for (const Monster& monster : monsters) {
      const int dx = next_x - (monster.x * tile + tile / 2);
      const int dy = next_y - (monster.y * tile + tile / 2);
      if (monster.alive && dx >= -108 && dx <= 108 && dy >= -108 && dy <= 108) {
        return false;
      }
    }
    return true;
  }

  bool falling_monsters() const {
    for (int ticks : fall_ticks) {
      if (ticks) {
        return true;
      }
    }
    return false;
  }

  void advance_animation() {
    ++animation_tick;
    for (unsigned int i = 0; i < monster_count; ++i) {
      if (attack_ticks[i]) {
        --attack_ticks[i];
      }
      if (fall_ticks[i]) {
        --fall_ticks[i];
      }
    }
    if (recoil) {
      --recoil;
    }
    if (reload) {
      --reload;
    }
    if (sound_ticks && --sound_ticks == 0) {
      if (shot_high_tone) {
        PcSpeaker::start(220);
        sound_ticks = 8;
        shot_high_tone = false;
      } else {
        PcSpeaker::stop();
      }
    }
  }

  void update(Input& input) {
    advance_animation();
    if (remaining == 0) {
      return;
    }
    heading = (heading + 360 + static_cast<int>(input.held(right)) -
               static_cast<int>(input.held(left))) % 360;
    const Direction direction = facing();
    const int motion = static_cast<int>(input.held(forward)) - static_cast<int>(input.held(backward));
    if (motion) {
      const int next_x = x + direction.x * 6 * motion;
      const int next_y = y + direction.y * 6 * motion;
      bool moved = false;
      if (next_x != x && can_move(next_x, y)) {
        x = next_x;
        moved = true;
      }
      if (next_y != y && can_move(x, next_y)) {
        y = next_y;
        moved = true;
      }
      if (moved) {
        walk_phase = (walk_phase + 12) % 360;
      }
    } else {
      walk_phase = 0;
    }

    if (damage_delay) {
      --damage_delay;
    }
    if (!reload && (input.held(fire) || input.pressed_fire)) {
      const Hit hit = cast(direction, 0);
      if (hit.monster) {
        hit.monster->alive = false;
        fall_ticks[hit.monster - monsters] = fall_duration;
        --remaining;
      }
      recoil = 11;
      reload = 26;
      PcSpeaker::start(440);
      shot_high_tone = true;
      sound_ticks = 6;
    }
    input.pressed_fire = false;
    if (!damage_delay) {
      const Hit threat = cast(direction, 0);
      if (threat.monster && threat.depth < 3 * tile) {
        --health;
        attack_ticks[threat.monster - monsters] = simulation_hz / 5;
        damage_delay = simulation_hz * 3 / 4;
        if (!sound_ticks) {
          PcSpeaker::start(165);
          sound_ticks = 11;
        }
      }
    }
  }

public:
  void play(GJTecOS& terminal) {
    terminal.printf("\nESTACAO ZERO - Derrote os tres monstros da estacao.\n");
    terminal.printf("Segure W/S para mover, A/D para girar, Espaco para disparar.\n");
    terminal.printf("Enter inicia, Esc sai. Verde: energia. Laranja: monstros. FPS no topo.\n");
    int key;
    do {
      key = terminal.read_key(false);
    } while (key != '\n' && key != GJTecOS::Escape);
    if (key == GJTecOS::Escape) {
      return;
    }

    const uint64_t rate = calibrate_counter();
    if (rate < simulation_hz) {
      terminal.printf("Relogio do jogo indisponivel.\n");
      return;
    }
    Graphics gfx;
    const char* error = gfx.begin();
    if (*error != '\0') {
      terminal.printf(error);
      return;
    }

    const uint64_t tick_step = rate / simulation_hz;
    const uint64_t frame_step = rate / frame_hz;
    uint64_t next_tick = counter();
    uint64_t next_frame = next_tick;
    uint64_t fps_start = next_tick;
    unsigned int frames = 0;
    unsigned int fps = 0;
    Input input;
    while (health && (remaining || falling_monsters()) && !input.escaped) {
      input.poll(terminal);
      if (input.escaped) {
        break;
      }
      const uint64_t now = counter();
      if (now >= next_tick) {
        if (now - next_tick > 8 * tick_step) {
          next_tick = now - 8 * tick_step;
        }
        do {
          update(input);
          next_tick += tick_step;
        } while (now >= next_tick && health && (remaining || falling_monsters()));
      }
      if (now >= next_frame) {
        if (now - fps_start >= rate) {
          fps = (frames * rate + (now - fps_start) / 2) / (now - fps_start);
          fps_start = now;
          frames = 0;
        }
        draw(gfx, fps);
        ++frames;
        next_frame += ((now - next_frame) / frame_step + 1) * frame_step;
      } else {
        asm volatile("pause");
      }
    }
    if (sound_ticks && remaining == 0) {
      PcSpeaker::tone(220, 65);
    }
    PcSpeaker::stop();
    if (remaining == 0) {
      PcSpeaker::tone(523, 85);
      PcSpeaker::tone(659, 85);
      PcSpeaker::tone(784, 150);
    } else if (health == 0) {
      PcSpeaker::tone(330, 100);
      PcSpeaker::tone(247, 100);
      PcSpeaker::tone(165, 170);
    }
    gfx.end();
    terminal.printf(remaining == 0 ? "Estacao segura. Voce venceu!\n" :
                    health == 0 ? "Energia esgotada. Fim de jogo.\n" :
                                  "Voce saiu da Estacao Zero.\n");
  }
};

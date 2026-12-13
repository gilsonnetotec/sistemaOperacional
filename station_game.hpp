#pragma once

#include "graphics.hpp"
#include "pc_speaker.hpp"

// Estacao Zero, a turn-based first-person maze.
class StationGame {
  static constexpr int tile = 256;
  static constexpr int step = 16;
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
  static constexpr Direction directions[] = {{1, 0}, {0, 1}, {-1, 0}, {0, -1}};
  struct Drone { int x, y; bool alive = true; };
  struct Hit { int depth; Drone* drone; };

  Drone drones[3] = {{4, 1}, {8, 3}, {2, 6}};
  int x = tile + tile / 2;
  int y = tile + tile / 2;
  unsigned int heading = 0;
  int health = max_health;
  int remaining = sizeof(drones) / sizeof(drones[0]);

  static bool wall(int px, int py) {
    return px < 0 || py < 0 || px >= width * tile || py >= height * tile ||
           map[py / tile][px / tile] == '#';
  }

  Hit cast(int offset) {
    const Direction forward = directions[heading];
    for (int depth = step;; depth += step) {
      const int side = depth * offset / Graphics::width;
      const int px = x + forward.x * depth - forward.y * side;
      const int py = y + forward.y * depth + forward.x * side;
      if (wall(px, py)) {
        return {depth, nullptr};
      }
      for (Drone& drone : drones) {
        const int dx = px - (drone.x * tile + tile / 2);
        const int dy = py - (drone.y * tile + tile / 2);
        if (drone.alive && dx >= -64 && dx <= 64 && dy >= -64 && dy <= 64) {
          return {depth, &drone};
        }
      }
    }
  }

  void draw(Graphics& gfx, bool fired) {
    gfx.clear(0x171c32);
    gfx.set_color(0x33303c);
    gfx.move(0, Graphics::height / 2);
    gfx.rectangle(Graphics::width, Graphics::height / 2);
    for (int col = 0; col < Graphics::width; ++col) {
      const Hit hit = cast(col - Graphics::width / 2);
      const int scale = hit.drone ? 100 : 200;
      int half = scale * tile / hit.depth / 2;
      if (half > Graphics::height / 2 - 1) {
        half = Graphics::height / 2 - 1;
      }
      const unsigned int shade = 180 * tile / (tile + hit.depth);
      gfx.set_color(hit.drone ? 0xff6028 : (shade / 3 << 16) | (shade << 8) | (shade + 28));
      gfx.move(col, Graphics::height / 2 - half);
      gfx.line(col, Graphics::height / 2 + half);
    }
    gfx.set_color(fired ? 0xffce52 : 0xe4eef2);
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
    gfx.present();
  }

  void move(int direction) {
    const Direction forward = directions[heading];
    const int next_x = x + forward.x * tile * direction;
    const int next_y = y + forward.y * tile * direction;
    if (wall(next_x, next_y)) {
      return;
    }
    for (const Drone& drone : drones) {
      if (drone.alive && drone.x == next_x / tile && drone.y == next_y / tile) {
        return;
      }
    }
    x = next_x;
    y = next_y;
  }

public:
  void play(GJTecOS& terminal) {
    terminal.printf("\nESTACAO ZERO - Desative os tres drones da estacao.\n");
    terminal.printf("W/S move, A/D gira, Espaco dispara, Esc sai. Enter inicia.\n");
    terminal.printf("Na tela: barras verdes mostram energia e laranjas mostram drones.\n");
    int key;
    do {
      key = terminal.read_key(false);
    } while (key != '\n' && key != GJTecOS::Escape);
    if (key == GJTecOS::Escape) {
      return;
    }

    Graphics gfx;
    const char* error = gfx.begin();
    if (*error != '\0') {
      terminal.printf(error);
      return;
    }
    draw(gfx, false);
    while (health && remaining) {
      key = terminal.read_key(true);
      if (key == GJTecOS::Escape) {
        break;
      }
      switch (key) {
        case 'w': case GJTecOS::Up: move(1); break;
        case 's': case GJTecOS::Down: move(-1); break;
        case 'a': case GJTecOS::Left: heading = (heading + 3) % 4; break;
        case 'd': case GJTecOS::Right: heading = (heading + 1) % 4; break;
        case ' ': {
          const Hit hit = cast(0);
          if (hit.drone) {
            hit.drone->alive = false;
            --remaining;
          }
          break;
        }
        default: continue;
      }
      const Hit threat = cast(0);
      const bool took_damage = threat.drone && threat.depth < 3 * tile;
      if (took_damage) {
        --health;
      }
      draw(gfx, key == ' ');
      if (key == ' ') {
        PcSpeaker::tone(440, 45);
        PcSpeaker::tone(220, 65);
      }
      if (took_damage) {
        PcSpeaker::tone(165, 90);
      }
    }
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

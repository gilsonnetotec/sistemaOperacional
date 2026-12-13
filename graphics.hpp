#pragma once

#include "kernel_runtime.hpp"

class Graphics {
public:
  static constexpr int width = 320;
  static constexpr int height = 240;

  struct Vector {
    int64_t x, y, z;
  };

private:
  static constexpr unsigned int pixels = width * height;
  static constexpr unsigned int vector_limit = 32;
  static constexpr int near_plane = 8;
  static constexpr int coordinate_limit = 4096;

  struct Point {
    int x, y;
  };
  struct Projected {
    Point point;
    uint16_t depth;
  };
  struct VectorSlot {
    unsigned int id = 0;
    Vector vector{};
  };
  struct VgaState {
    uint8_t misc;
    uint8_t sequencer[5];
    uint8_t crtc[25];
    uint8_t controller[9];
    uint8_t attributes[21];
  };

  static Graphics* owner;
  VgaState vga{};
  uint16_t* buffer = nullptr;
  uint16_t* depths = nullptr;
  uint8_t* video_backup = nullptr;
  bool saved_video = false;
  uint16_t color = 0xffff;
  Point pen{};
  Vector camera{};
  int focal = 160;
  VectorSlot vectors[vector_limit];
  unsigned int next_id = 1;

  static void save_vga(VgaState& state);
  static void restore_vga(const VgaState& state);
  static void transfer_video(uint8_t* bytes, bool write);
  void leave_video();
  static uint16_t rgb565(uint32_t rgb);
  static int64_t edge(Point a, Point b, Point p);
  static bool supported_coordinate(int64_t value);
  static bool supported_vector(Vector vector);
  static Vector intersect_near(Vector a, Vector b);
  Projected project(Vector point) const;
  void rasterize(Projected a, Projected b, Projected c);
  void plot(int x, int y);
  void draw_line(Point from, Point to);
  VectorSlot* find(unsigned int id);
  const VectorSlot* find(unsigned int id) const;

public:
  Graphics() = default;
  Graphics(const Graphics&) = delete;
  Graphics& operator=(const Graphics&) = delete;
  ~Graphics() { reset(); }

  static void restore_text_on_fault();
  static int sine_q12(int degrees);
  const char* begin();
  void end();
  void reset();
  bool active() const { return buffer != nullptr && owner == this; }

  void set_color(uint32_t rgb) { color = rgb565(rgb); }
  void clear(uint32_t rgb);
  void present();
  const char* pixel(int x, int y);
  const char* get_pixel(int x, int y, uint32_t& rgb) const;
  const char* move(int x, int y);
  const char* line(int x, int y);
  const char* rectangle(int w, int h);
  const char* circle(int radius);
  const char* set_camera(int x, int y, int z);
  const char* set_focal(int distance);
  const char* triangle(unsigned int a, unsigned int b, unsigned int c, bool wire);

  const char* vector(Vector value, uint32_t& result);
  const char* release_vector(unsigned int id);
  const char* vector_component(unsigned int id, int axis, uint32_t& result) const;
  const char* combine_vectors(unsigned int a, unsigned int b, bool subtract, uint32_t& result);
  const char* dot(unsigned int a, unsigned int b, uint32_t& result) const;
  const char* cross(unsigned int a, unsigned int b, uint32_t& result);
  const char* rotate_y(unsigned int id, int degrees, uint32_t& result);
  const char* vector_length(unsigned int id, uint32_t& result) const;

  static const char* example(const char* language);
};

#include "graphics.hpp"

namespace {
constexpr uint16_t vbe_index_port = 0x1ce;
constexpr uint16_t vbe_data_port = 0x1cf;
constexpr unsigned int bank_size = 65536;
constexpr uint16_t seq_port = 0x3c4;
constexpr uint16_t gfx_port = 0x3ce;

enum VbeRegister : uint16_t {
  id = 0, xres = 1, yres = 2, bpp = 3, enable = 4, bank = 5, virtual_width = 6
};

uint8_t read8(uint16_t port) {
  uint8_t value;
  asm volatile("inb %1, %0" : "=a"(value) : "Nd"(port));
  return value;
}

void write8(uint16_t port, uint8_t value) {
  asm volatile("outb %0, %1" : : "a"(value), "Nd"(port));
}

void write16(uint16_t port, uint16_t value) {
  asm volatile("outw %0, %1" : : "a"(value), "Nd"(port) : "memory");
}

void write_vbe(VbeRegister reg, uint16_t value) {
  write16(vbe_index_port, reg);
  write16(vbe_data_port, value);
}

uint16_t read_vbe(VbeRegister reg) {
  write16(vbe_index_port, reg);
  uint16_t value;
  asm volatile("inw %1, %0" : "=a"(value) : "Nd"(vbe_data_port));
  return value;
}

uint8_t read_indexed(uint16_t port, unsigned int index) {
  write8(port, index);
  return read8(port + 1);
}

void write_indexed(uint16_t port, unsigned int index, uint8_t value) {
  write8(port, index);
  write8(port + 1, value);
}

int minimum(int a, int b) { return a < b ? a : b; }
int maximum(int a, int b) { return a > b ? a : b; }
int absolute(int value) { return value < 0 ? -value : value; }

} // namespace

// Signed Q12 sine, using symmetry to reduce the lookup table to a quarter turn.
int Graphics::sine_q12(int degrees) {
  static constexpr int quarter_turn[] = {
    0, 71, 143, 214, 286, 357, 428, 499, 570, 641, 711, 782, 852,
    921, 991, 1060, 1129, 1198, 1266, 1334, 1401, 1468, 1534, 1600, 1666, 1731,
    1796, 1860, 1923, 1986, 2048, 2110, 2171, 2231, 2290, 2349, 2408, 2465, 2522,
    2578, 2633, 2687, 2741, 2793, 2845, 2896, 2946, 2996, 3044, 3091, 3138, 3183,
    3228, 3271, 3314, 3355, 3396, 3435, 3474, 3511, 3547, 3582, 3617, 3650, 3681,
    3712, 3742, 3770, 3798, 3824, 3849, 3873, 3896, 3917, 3937, 3956, 3974, 3991,
    4006, 4021, 4034, 4046, 4056, 4065, 4074, 4080, 4086, 4090, 4094, 4095, 4096
  };
  degrees %= 360;
  if (degrees < 0) {
    degrees += 360;
  }
  const bool negative = degrees >= 180;
  degrees %= 180;
  if (degrees > 90) {
    degrees = 180 - degrees;
  }
  const int value = quarter_turn[degrees];
  return negative ? -value : value;
}

Graphics* Graphics::owner = nullptr;

void Graphics::save_vga(VgaState& state) {
  state.misc = read8(0x3cc);
  const uint16_t crtc = state.misc & 1 ? 0x3d4 : 0x3b4;
  const uint16_t status = crtc + 6;
  for (unsigned int i = 0; i < sizeof(state.sequencer); ++i) {
    state.sequencer[i] = read_indexed(seq_port, i);
  }
  for (unsigned int i = 0; i < sizeof(state.crtc); ++i) {
    state.crtc[i] = read_indexed(crtc, i);
  }
  for (unsigned int i = 0; i < sizeof(state.controller); ++i) {
    state.controller[i] = read_indexed(gfx_port, i);
  }
  for (unsigned int i = 0; i < sizeof(state.attributes); ++i) {
    read8(status);
    write8(0x3c0, i | 0x20);
    state.attributes[i] = read8(0x3c1);
  }
  read8(status);
  write8(0x3c0, 0x20);
}

void Graphics::restore_vga(const VgaState& state) {
  write8(0x3c2, state.misc);
  const uint16_t crtc = state.misc & 1 ? 0x3d4 : 0x3b4;
  const uint16_t status = crtc + 6;
  for (unsigned int i = 0; i < sizeof(state.sequencer); ++i) {
    write_indexed(seq_port, i, state.sequencer[i]);
  }
  write_indexed(crtc, 0x11, state.crtc[0x11] & 0x7f);
  for (unsigned int i = 0; i < sizeof(state.crtc); ++i) {
    write_indexed(crtc, i, state.crtc[i]);
  }
  for (unsigned int i = 0; i < sizeof(state.controller); ++i) {
    write_indexed(gfx_port, i, state.controller[i]);
  }
  for (unsigned int i = 0; i < sizeof(state.attributes); ++i) {
    read8(status);
    write8(0x3c0, i);
    write8(0x3c0, state.attributes[i]);
  }
  read8(status);
  write8(0x3c0, 0x20);
}

void Graphics::transfer_video(uint8_t* bytes, bool write) {
  auto* aperture = reinterpret_cast<volatile uint8_t*>(0xa0000);
  constexpr unsigned int size = pixels * sizeof(uint16_t);
  for (unsigned int offset = 0; offset < size; offset += bank_size) {
    write_vbe(bank, offset / bank_size);
    const unsigned int remaining = size - offset;
    const unsigned int count = remaining < bank_size ? remaining : bank_size;
    if (write) {
      const uint8_t* source = bytes + offset;
      volatile uint8_t* destination = aperture;
      uint64_t words = count / sizeof(uint32_t);
      static_assert(size % sizeof(uint32_t) == 0 && bank_size % sizeof(uint32_t) == 0);
      asm volatile("cld; rep movsl" : "+S"(source), "+D"(destination), "+c"(words)
                   : : "memory", "cc");
    } else {
      for (unsigned int i = 0; i < count; ++i) {
        bytes[offset + i] = aperture[i];
      }
    }
  }
}

const char* Graphics::begin() {
  if (owner) {
    return "Modo grafico ja esta ativo.";
  }
  const uint16_t version = read_vbe(id);
  if (version < 0xb0c0 || version > 0xb0c5 || (read_vbe(enable) & 1)) {
    return "Modo grafico requer VGA padrao com Bochs VBE e console em texto.";
  }

  buffer = static_cast<uint16_t*>(malloc(pixels * sizeof(uint16_t) * 3));
  if (!buffer) {
    return "Memoria insuficiente para o modo grafico.";
  }
  depths = buffer + pixels;
  video_backup = reinterpret_cast<uint8_t*>(depths + pixels);
  save_vga(vga);
  owner = this;
  write_vbe(enable, 0);
  write_vbe(xres, width);
  write_vbe(yres, height);
  write_vbe(bpp, 16);
  // VGA text and font planes share VRAM with the graphics mode.
  write_vbe(enable, 0x81);
  if (read_vbe(xres) != width || read_vbe(yres) != height ||
      read_vbe(virtual_width) != width || read_vbe(bpp) != 16) {
    end();
    return "A placa recusou o modo grafico de 320x240.";
  }
  transfer_video(video_backup, false);
  saved_video = true;
  pen = {};
  camera = {};
  focal = 160;
  color = 0xffff;
  clear(0);
  present();
  return "";
}

void Graphics::leave_video() {
  if (owner != this) {
    return;
  }
  if (saved_video) {
    transfer_video(video_backup, true);
    saved_video = false;
  }
  write_vbe(enable, 0);
  restore_vga(vga);
  owner = nullptr;
}

void Graphics::end() {
  leave_video();
  free(buffer);
  buffer = nullptr;
  depths = nullptr;
  video_backup = nullptr;
}

void Graphics::reset() {
  end();
  for (auto& slot : vectors) {
    slot = {};
  }
  next_id = 1;
}

void Graphics::restore_text_on_fault() {
  if (owner) {
    owner->leave_video();
  }
}

uint16_t Graphics::rgb565(uint32_t rgb) {
  return static_cast<uint16_t>(((rgb >> 8) & 0xf800u) | ((rgb >> 5) & 0x07e0u) | ((rgb >> 3) & 0x001fu));
}

void Graphics::clear(uint32_t rgb) {
  const uint16_t background = rgb565(rgb);
  for (unsigned int i = 0; i < pixels; ++i) {
    buffer[i] = background;
    depths[i] = 0;
  }
}

void Graphics::present() {
  transfer_video(reinterpret_cast<uint8_t*>(buffer), true);
}

bool Graphics::supported_coordinate(int64_t value) {
  return value >= -coordinate_limit && value <= coordinate_limit;
}

bool Graphics::supported_vector(Vector value) {
  return supported_coordinate(value.x) && supported_coordinate(value.y) && supported_coordinate(value.z);
}

void Graphics::plot(int x, int y) {
  if (x >= 0 && x < width && y >= 0 && y < height) {
    buffer[y * width + x] = color;
  }
}

const char* Graphics::pixel(int x, int y) {
  if (!supported_coordinate(x) || !supported_coordinate(y)) {
    return "Coordenada de pixel fora do intervalo.";
  }
  plot(x, y);
  return "";
}

const char* Graphics::get_pixel(int x, int y, uint32_t& rgb) const {
  if (x < 0 || x >= width || y < 0 || y >= height) {
    return "Pixel fora da tela.";
  }
  const uint16_t packed = buffer[y * width + x];
  const uint32_t r = packed >> 11;
  const uint32_t g = (packed >> 5) & 63;
  const uint32_t b = packed & 31;
  rgb = ((r << 3 | r >> 2) << 16) | ((g << 2 | g >> 4) << 8) | (b << 3 | b >> 2);
  return "";
}

const char* Graphics::move(int x, int y) {
  if (!supported_coordinate(x) || !supported_coordinate(y)) {
    return "Posicao do cursor grafico fora do intervalo.";
  }
  pen = {x, y};
  return "";
}

void Graphics::draw_line(Point from, Point to) {
  const auto region = [](Point point) {
    return (point.x < 0 ? 1u : 0u) | (point.x >= width ? 2u : 0u) |
           (point.y < 0 ? 4u : 0u) | (point.y >= height ? 8u : 0u);
  };
  for (;;) {
    const unsigned int start = region(from);
    const unsigned int end = region(to);
    if ((start | end) == 0) {
      break;
    }
    if (start & end) {
      return;
    }
    Point& outside = start != 0 ? from : to;
    const unsigned int flags = start != 0 ? start : end;
    if (flags & 12) {
      const int y = flags & 4 ? 0 : height - 1;
      outside.x = from.x + static_cast<int>(
          static_cast<int64_t>(to.x - from.x) * (y - from.y) / (to.y - from.y));
      outside.y = y;
    } else {
      const int x = flags & 1 ? 0 : width - 1;
      outside.y = from.y + static_cast<int>(
          static_cast<int64_t>(to.y - from.y) * (x - from.x) / (to.x - from.x));
      outside.x = x;
    }
  }

  const int dx = absolute(to.x - from.x);
  const int dy = -absolute(to.y - from.y);
  const int sx = from.x < to.x ? 1 : -1;
  const int sy = from.y < to.y ? 1 : -1;
  int error = dx + dy;
  for (;;) {
    plot(from.x, from.y);
    if (from.x == to.x && from.y == to.y) {
      return;
    }
    const int twice = 2 * error;
    if (twice >= dy) {
      error += dy;
      from.x += sx;
    }
    if (twice <= dx) {
      error += dx;
      from.y += sy;
    }
  }
}

const char* Graphics::line(int x, int y) {
  if (!supported_coordinate(x) || !supported_coordinate(y)) {
    return "Extremo de linha fora do intervalo.";
  }
  draw_line(pen, {x, y});
  pen = {x, y};
  return "";
}

const char* Graphics::rectangle(int w, int h) {
  if (w <= 0 || h <= 0 || w > coordinate_limit || h > coordinate_limit) {
    return "Tamanho de retangulo invalido.";
  }
  const int right = minimum(width, pen.x + w);
  const int bottom = minimum(height, pen.y + h);
  for (int y = maximum(0, pen.y); y < bottom; ++y) {
    for (int x = maximum(0, pen.x); x < right; ++x) {
      buffer[y * width + x] = color;
    }
  }
  return "";
}

const char* Graphics::circle(int radius) {
  if (radius < 0 || radius > coordinate_limit) {
    return "Raio de circulo invalido.";
  }
  int x = radius;
  int y = 0;
  int error = 1 - radius;
  while (x >= y) {
    plot(pen.x + x, pen.y + y); plot(pen.x - x, pen.y + y);
    plot(pen.x + x, pen.y - y); plot(pen.x - x, pen.y - y);
    plot(pen.x + y, pen.y + x); plot(pen.x - y, pen.y + x);
    plot(pen.x + y, pen.y - x); plot(pen.x - y, pen.y - x);
    ++y;
    if (error < 0) {
      error += 2 * y + 1;
    } else {
      --x;
      error += 2 * (y - x) + 1;
    }
  }
  return "";
}

const char* Graphics::set_camera(int x, int y, int z) {
  if (!supported_vector({x, y, z})) {
    return "Posicao de camera fora do intervalo.";
  }
  camera = {x, y, z};
  return "";
}

const char* Graphics::set_focal(int distance) {
  if (distance < 16 || distance > 512) {
    return "Foco deve estar entre 16 e 512 pixels.";
  }
  focal = distance;
  return "";
}

Graphics::Vector Graphics::intersect_near(Vector a, Vector b) {
  const int64_t distance = near_plane - a.z;
  return {a.x + (b.x - a.x) * distance / (b.z - a.z),
          a.y + (b.y - a.y) * distance / (b.z - a.z), near_plane};
}

Graphics::Projected Graphics::project(Vector point) const {
  return {{width / 2 + static_cast<int>(point.x * focal / point.z),
           height / 2 - static_cast<int>(point.y * focal / point.z)},
          static_cast<uint16_t>(65535 * near_plane / point.z)};
}

int64_t Graphics::edge(Point a, Point b, Point p) {
  return static_cast<int64_t>(b.x - a.x) * (p.y - a.y) -
         static_cast<int64_t>(b.y - a.y) * (p.x - a.x);
}

void Graphics::rasterize(Projected a, Projected b, Projected c) {
  int64_t area = edge(a.point, b.point, c.point);
  if (area == 0) {
    return;
  }
  if (area < 0) {
    const Projected old_b = b;
    b = c;
    c = old_b;
    area = -area;
  }
  const int left = maximum(0, minimum(a.point.x, minimum(b.point.x, c.point.x)));
  const int right = minimum(width - 1, maximum(a.point.x, maximum(b.point.x, c.point.x)));
  const int top = maximum(0, minimum(a.point.y, minimum(b.point.y, c.point.y)));
  const int bottom = minimum(height - 1, maximum(a.point.y, maximum(b.point.y, c.point.y)));

  for (int y = top; y <= bottom; ++y) {
    for (int x = left; x <= right; ++x) {
      const int64_t wa = edge(b.point, c.point, {x, y});
      const int64_t wb = edge(c.point, a.point, {x, y});
      const int64_t wc = edge(a.point, b.point, {x, y});
      if (wa >= 0 && wb >= 0 && wc >= 0) {
        const auto depth = static_cast<uint16_t>((wa * a.depth + wb * b.depth + wc * c.depth) / area);
        const unsigned int position = y * width + x;
        if (depth > depths[position]) {
          depths[position] = depth;
          buffer[position] = color;
        }
      }
    }
  }
}

const char* Graphics::triangle(unsigned int a, unsigned int b, unsigned int c, bool wire) {
  const unsigned int ids[] = {a, b, c};
  Vector input[3];
  for (unsigned int i = 0; i < 3; ++i) {
    const VectorSlot* slot = find(ids[i]);
    if (!slot) {
      return "Vertice 3D inexistente.";
    }
    const Vector point = slot->vector;
    input[i] = {point.x - camera.x, point.y - camera.y, point.z - camera.z};
  }

  Projected clipped[4];
  unsigned int size = 0;
  Vector previous = input[2];
  for (Vector current : input) {
    if ((previous.z >= near_plane) != (current.z >= near_plane)) {
      clipped[size++] = project(intersect_near(previous, current));
    }
    if (current.z >= near_plane) {
      clipped[size++] = project(current);
    }
    previous = current;
  }
  if (size < 3) {
    return "";
  }
  if (wire) {
    for (unsigned int i = 0; i < size; ++i) {
      draw_line(clipped[i].point, clipped[(i + 1) % size].point);
    }
  } else {
    for (unsigned int i = 1; i + 1 < size; ++i) {
      rasterize(clipped[0], clipped[i], clipped[i + 1]);
    }
  }
  return "";
}

Graphics::VectorSlot* Graphics::find(unsigned int id) {
  for (auto& slot : vectors) {
    if (id != 0 && slot.id == id) {
      return &slot;
    }
  }
  return nullptr;
}

const Graphics::VectorSlot* Graphics::find(unsigned int id) const {
  for (const auto& slot : vectors) {
    if (id != 0 && slot.id == id) {
      return &slot;
    }
  }
  return nullptr;
}

const char* Graphics::vector(Vector value, uint32_t& result) {
  if (!supported_vector(value)) {
    return "Componentes do vetor devem estar entre -4096 e 4096.";
  }
  for (auto& slot : vectors) {
    if (slot.id == 0) {
      result = next_id++;
      slot = {result, value};
      return "";
    }
  }
  return "Limite de 32 vetores simultaneos atingido.";
}

const char* Graphics::release_vector(unsigned int id) {
  VectorSlot* slot = find(id);
  if (!slot) {
    return "Vetor inexistente.";
  }
  *slot = {};
  return "";
}

const char* Graphics::vector_component(unsigned int id, int axis, uint32_t& result) const {
  const VectorSlot* slot = find(id);
  if (!slot || axis < 0 || axis > 2) {
    return "Vetor inexistente ou eixo fora do intervalo 0 a 2.";
  }
  const Vector vector = slot->vector;
  result = static_cast<uint32_t>(axis == 0 ? vector.x : (axis == 1 ? vector.y : vector.z));
  return "";
}

const char* Graphics::combine_vectors(unsigned int a, unsigned int b, bool subtract, uint32_t& result) {
  const VectorSlot* one = find(a);
  const VectorSlot* two = find(b);
  if (!one || !two) {
    return "Vetor inexistente.";
  }
  const Vector x = one->vector, y = two->vector;
  const int sign = subtract ? -1 : 1;
  return vector({x.x + sign * y.x, x.y + sign * y.y, x.z + sign * y.z}, result);
}

const char* Graphics::dot(unsigned int a, unsigned int b, uint32_t& result) const {
  const VectorSlot* one = find(a);
  const VectorSlot* two = find(b);
  if (!one || !two) {
    return "Vetor inexistente.";
  }
  const Vector x = one->vector, y = two->vector;
  result = static_cast<uint32_t>(x.x * y.x + x.y * y.y + x.z * y.z);
  return "";
}

const char* Graphics::cross(unsigned int a, unsigned int b, uint32_t& result) {
  const VectorSlot* one = find(a);
  const VectorSlot* two = find(b);
  if (!one || !two) {
    return "Vetor inexistente.";
  }
  const Vector x = one->vector, y = two->vector;
  return vector({x.y * y.z - x.z * y.y, x.z * y.x - x.x * y.z, x.x * y.y - x.y * y.x}, result);
}

const char* Graphics::rotate_y(unsigned int id, int degrees, uint32_t& result) {
  const VectorSlot* slot = find(id);
  if (!slot) {
    return "Vetor inexistente.";
  }
  degrees %= 360;
  const int sin = sine_q12(degrees), cos = sine_q12(degrees + 90);
  const Vector v = slot->vector;
  return vector({(v.x * cos + v.z * sin) / 4096, v.y, (v.z * cos - v.x * sin) / 4096}, result);
}

const char* Graphics::vector_length(unsigned int id, uint32_t& result) const {
  uint32_t squared;
  const char* error = dot(id, id, squared);
  if (*error != '\0') {
    return error;
  }
  unsigned int low = 0;
  unsigned int high = 8192;
  while (high - low > 1) {
    const unsigned int middle = (low + high) / 2;
    if (middle * middle <= squared) {
      low = middle;
    } else {
      high = middle;
    }
  }
  result = low;
  return "";
}

const char* Graphics::example(const char* language) {
  if (language[0] == 'c' && language[1] == '\0') {
    return
        "#include <gjgfx.h>\n"
        "#include <gj3d.h>\n"
        "int main(void) {\n"
        "  int a = v3(-50, -35, 100);\n"
        "  int b = v3(50, -35, 100);\n"
        "  int c = v3(0, 45, 100);\n"
        "  int d = v3(-90, -70, 160);\n"
        "  int e = v3(90, -70, 160);\n"
        "  int f = v3(0, 80, 160);\n"
        "  gfx_begin();\n"
        "  gfx_clear(gfx_rgb(16, 24, 40));\n"
        "  gfx_color(gfx_rgb(231, 70, 64));\n"
        "  gfx_triangle(a, b, c);\n"
        "  gfx_color(gfx_rgb(62, 119, 245));\n"
        "  gfx_triangle(d, e, f);\n"
        "  gfx_color(gfx_rgb(255, 218, 96));\n"
        "  gfx_move(20, 24);\n"
        "  gfx_circle(10);\n"
        "  gfx_pixel(20, 24);\n"
        "  gfx_present();\n"
        "  gfx_wait();\n"
        "  gfx_end();\n"
        "  return 0;\n"
        "}\n";
  }
  if (language[0] == 'c' && language[1] == 'p' && language[2] == 'p' && language[3] == '\0') {
    return
        "#include <gjgfx.h>\n"
        "#include <gj3d.h>\n"
        "int main() {\n"
        "  const int a = v3_ry(v3(-50, -35, -20), 28);\n"
        "  const int b = v3_ry(v3(50, -35, -20), 28);\n"
        "  const int c = v3_ry(v3(0, -35, 55), 28);\n"
        "  const int d = v3_ry(v3(0, 58, 0), 28);\n"
        "  gfx_begin();\n"
        "  gfx_clear(gfx_rgb(20, 30, 42));\n"
        "  gfx_camera(50, 0, -150);\n"
        "  gfx_color(gfx_rgb(85, 208, 167));\n"
        "  gfx_triangle(a, b, d);\n"
        "  gfx_color(gfx_rgb(93, 153, 244));\n"
        "  gfx_triangle(b, c, d);\n"
        "  gfx_color(gfx_rgb(255, 163, 87));\n"
        "  gfx_triangle(c, a, d);\n"
        "  gfx_color(gfx_rgb(148, 110, 220));\n"
        "  gfx_triangle(a, b, c);\n"
        "  gfx_present();\n"
        "  gfx_wait();\n"
        "  gfx_end();\n"
        "  return 0;\n"
        "}\n";
  }
  if (language[0] == 'a' && language[1] == 's' && language[2] == 'm' && language[3] == '\0') {
    return
        "call gfx_begin\n"
        "mov eax, 0x142032\n"
        "call gfx_clear\n"
        "mov eax, 0xf7c45c\n"
        "call gfx_color\n"
        "mov eax, 20\n"
        "mov ebx, 20\n"
        "call gfx_move\n"
        "mov eax, 80\n"
        "mov ebx, 30\n"
        "call gfx_rect\n"
        "mov eax, 120\n"
        "mov ebx, 80\n"
        "call gfx_move\n"
        "mov eax, 280\n"
        "mov ebx, 200\n"
        "call gfx_line\n"
        "; Primeiros vetores do programa: IDs 1, 2 e 3.\n"
        "mov eax, 0\n"
        "mov ebx, 35\n"
        "mov ecx, 90\n"
        "call v3\n"
        "mov eax, 45\n"
        "mov ebx, 50\n"
        "mov ecx, 100\n"
        "call v3\n"
        "mov eax, 30\n"
        "mov ebx, 0\n"
        "mov ecx, 80\n"
        "call v3\n"
        "mov eax, 0x48c9ad\n"
        "call gfx_color\n"
        "mov eax, 1\n"
        "mov ebx, 2\n"
        "mov ecx, 3\n"
        "call gfx_triangle\n"
        "call gfx_present\n"
        "call gfx_wait\n"
        "call gfx_end\n"
        "ret\n";
  }
  return nullptr;
}

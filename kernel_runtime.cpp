#include "kernel_runtime.hpp"
#include <memory>
#include <new>

namespace {
using Size = __SIZE_TYPE__;
using Address = __UINTPTR_TYPE__;

constexpr Size heap_size = 512 * 1024;
constexpr Size alignment = 16;

struct alignas(alignment) Block {
  Size size;
  Block* next;
  bool available;
};

alignas(alignment) unsigned char heap[heap_size];
Block* first = nullptr;

Block* locate(void* pointer) {
  for (Block* block = first; block; block = block->next) {
    if (static_cast<void*>(block + 1) == pointer && !block->available) {
      return block;
    }
  }
  return nullptr;
}

void merge_free_blocks() {
  for (Block* block = first; block && block->next;) {
    if (block->available && block->next->available) {
      block->size += sizeof(Block) + block->next->size;
      block->next = block->next->next;
    } else {
      block = block->next;
    }
  }
}

void split(Block* block, Size size) {
  if (block->size - size >= sizeof(Block) + alignment) {
    auto* end = reinterpret_cast<unsigned char*>(block + 1) + size;
    block->next = new (end) Block{block->size - size - sizeof(Block), block->next, true};
    block->size = size;
  }
}

void print_size(GJTecOS& terminal, Size value) {
  char digits[20];
  unsigned int count = 0;
  do {
    digits[count++] = '0' + value % 10;
    value /= 10;
  } while (value != 0);
  while (count != 0) {
    terminal.put_char(digits[--count]);
  }
}

struct ProbeError {
  int code;
};

struct ProbeCleanup {
  volatile bool& cleaned;
  ~ProbeCleanup() { cleaned = true; }
};

[[gnu::noinline]] void raise_probe(volatile bool& cleaned) {
  ProbeCleanup probe{cleaned};
  throw ProbeError{17};
}

struct alignas(64) AlignedProbe {
  unsigned int value;
};

void* allocate_aligned(Size size, Size requested_alignment) {
  if (size > heap_size - sizeof(Block) || requested_alignment > heap_size) {
    return nullptr;
  }
  if (size == 0) {
    size = 1;
  }
  size = (size + alignment - 1) & ~(alignment - 1);
  if (requested_alignment < alignment) {
    requested_alignment = alignment;
  }
  if (!first) {
    first = new (heap) Block{heap_size - sizeof(Block), nullptr, true};
  }

  const Address mask = requested_alignment - 1;
  for (Block* block = first; block; block = block->next) {
    if (!block->available) {
      continue;
    }
    const Address start = reinterpret_cast<Address>(block + 1);
    Address payload = (start + mask) & ~mask;
    if (payload != start && payload - start < sizeof(Block) + alignment) {
      payload = (start + sizeof(Block) + alignment + mask) & ~mask;
    }
    const Size gap = payload - start;
    if (gap > block->size || size > block->size - gap) {
      continue;
    }
    if (gap != 0) {
      auto* aligned_block = new (reinterpret_cast<Block*>(payload) - 1)
          Block{block->size - gap, block->next, true};
      block->size = gap - sizeof(Block);
      block->next = aligned_block;
      block = aligned_block;
    }
    split(block, size);
    block->available = false;
    return block + 1;
  }
  return nullptr;
}

} // namespace

extern "C" void* malloc(Size size) noexcept {
  return allocate_aligned(size, alignment);
}

extern "C" int posix_memalign(void** result, Size boundary, Size size) noexcept {
  if (boundary < sizeof(void*) || (boundary & (boundary - 1)) != 0) {
    return 22;
  }
  void* pointer = allocate_aligned(size, boundary);
  if (!pointer) {
    return 12;
  }
  *result = pointer;
  return 0;
}

extern "C" void free(void* pointer) noexcept {
  if (Block* block = locate(pointer)) {
    block->available = true;
    merge_free_blocks();
  }
}

extern "C" void* memcpy(void* destination, const void* source, Size size) noexcept {
  auto* out = static_cast<unsigned char*>(destination);
  const auto* in = static_cast<const unsigned char*>(source);
  for (Size i = 0; i < size; ++i) {
    out[i] = in[i];
  }
  return destination;
}

extern "C" void* memmove(void* destination, const void* source, Size size) noexcept {
  if (reinterpret_cast<Address>(destination) <= reinterpret_cast<Address>(source)) {
    return memcpy(destination, source, size);
  }
  auto* out = static_cast<unsigned char*>(destination);
  const auto* in = static_cast<const unsigned char*>(source);
  while (size != 0) {
    --size;
    out[size] = in[size];
  }
  return destination;
}

extern "C" int memcmp(const void* left, const void* right, Size size) noexcept {
  const auto* a = static_cast<const unsigned char*>(left);
  const auto* b = static_cast<const unsigned char*>(right);
  for (Size i = 0; i < size; ++i) {
    if (a[i] != b[i]) {
      return a[i] - b[i];
    }
  }
  return 0;
}

extern "C" Size strlen(const char* text) noexcept {
  Size size = 0;
  while (text[size] != '\0') {
    ++size;
  }
  return size;
}

extern "C" int strcmp(const char* left, const char* right) noexcept {
  while (*left != '\0' && *left == *right) {
    ++left;
    ++right;
  }
  return static_cast<unsigned char>(*left) - static_cast<unsigned char>(*right);
}

extern "C" char* strchr(const char* text, int character) noexcept {
  const char target = static_cast<char>(character);
  while (*text != '\0' && *text != target) {
    ++text;
  }
  return *text == target ? const_cast<char*>(text) : nullptr;
}

extern "C" void* realloc(void* pointer, Size size) noexcept {
  if (!pointer) {
    return malloc(size);
  }
  if (size == 0) {
    free(pointer);
    return nullptr;
  }
  Block* block = locate(pointer);
  if (!block || size > heap_size - sizeof(Block)) {
    return nullptr;
  }
  const Size aligned = (size + alignment - 1) & ~(alignment - 1);
  if (block->size >= aligned) {
    split(block, aligned);
    merge_free_blocks();
    return pointer;
  }
  void* replacement = malloc(size);
  if (replacement) {
    memcpy(replacement, pointer, block->size);
    free(pointer);
  }
  return replacement;
}

extern "C" void* calloc(Size count, Size size) noexcept {
  if (size != 0 && count > heap_size / size) {
    return nullptr;
  }
  const Size total = count * size;
  auto* memory = static_cast<unsigned char*>(malloc(total));
  if (memory) {
    for (Size i = 0; i < total; ++i) {
      memory[i] = 0;
    }
  }
  return memory;
}

extern "C" [[noreturn]] void abort() noexcept {
  GJTecOS terminal;
  terminal.printf("Falha fatal no runtime nativo. Reinicie a maquina virtual.\n");
  for (;;) {
    asm volatile("cli; hlt");
  }
}

namespace __gnu_cxx {
void __verbose_terminate_handler() { abort(); }
}

extern "C" {
void __register_frame(const void* start);
extern const unsigned char __eh_frame_start[];
extern void (*start_ctors[])();
extern void (*end_ctors[])();

void runtime_init() {
  __register_frame(__eh_frame_start);
  for (auto* constructor = start_ctors; constructor != end_ctors; ++constructor) {
    (*constructor)();
  }
}

// Unwinding uses the frame table explicitly registered above. There is no dynamic loader.
int _dl_find_object(void*, void*) { return -1; }
char* secure_getenv(const char*) { return nullptr; }

// GCC's emergency exception pool uses this entry point to parse its tunables.
unsigned long __isoc23_strtoul(const char* text, char** end, int base) {
  const char* cursor = text;
  while (*cursor == ' ' || (*cursor >= '\t' && *cursor <= '\r')) {
    ++cursor;
  }
  const bool negative = *cursor == '-';
  if (negative || *cursor == '+') {
    ++cursor;
  }
  if ((base == 0 || base == 16) && cursor[0] == '0' && (cursor[1] == 'x' || cursor[1] == 'X')) {
    cursor += 2;
    base = 16;
  } else if ((base == 0 || base == 2) && cursor[0] == '0' && (cursor[1] == 'b' || cursor[1] == 'B')) {
    cursor += 2;
    base = 2;
  } else if (base == 0) {
    base = *cursor == '0' ? 8 : 10;
  }
  const char* digits = cursor;
  unsigned long value = 0;
  bool overflow = false;
  constexpr unsigned long limit = ~0ul;
  while (base >= 2 && base <= 36) {
    unsigned int digit = 36;
    if (*cursor >= '0' && *cursor <= '9') {
      digit = *cursor - '0';
    } else if (*cursor >= 'a' && *cursor <= 'z') {
      digit = 10 + *cursor - 'a';
    } else if (*cursor >= 'A' && *cursor <= 'Z') {
      digit = 10 + *cursor - 'A';
    }
    if (digit >= static_cast<unsigned int>(base)) {
      break;
    }
    if (value > (limit - digit) / base) {
      overflow = true;
    } else if (!overflow) {
      value = value * base + digit;
    }
    ++cursor;
  }
  if (end) {
    *end = const_cast<char*>(cursor == digits ? text : cursor);
  }
  return overflow ? limit : (negative ? 0ul - value : value);
}

struct ExceptionGlobals {
  void* caught;
  unsigned int uncaught;
};

ExceptionGlobals* __cxa_get_globals() {
  static ExceptionGlobals globals{};
  return &globals;
}
ExceptionGlobals* __cxa_get_globals_fast() { return __cxa_get_globals(); }

// The kernel schedules a single execution context and leaves hardware IRQs masked.
int pthread_mutex_lock(void* mutex) {
  auto* state = static_cast<unsigned int*>(mutex);
  if (__atomic_exchange_n(state, 1u, __ATOMIC_ACQUIRE) != 0) {
    abort();
  }
  return 0;
}
int pthread_mutex_unlock(void* mutex) {
  __atomic_store_n(static_cast<unsigned int*>(mutex), 0u, __ATOMIC_RELEASE);
  return 0;
}
int pthread_once(void* flag, void (*initialize)()) {
  auto* state = static_cast<unsigned int*>(flag);
  if (*state == 1) {
    abort();
  }
  if (*state == 0) {
    *state = 1;
    initialize();
    *state = 2;
  }
  return 0;
}
int pthread_cond_broadcast(void*) { return 0; }
int pthread_cond_wait(void*, void*) { abort(); }
}

void show_runtime(GJTecOS& terminal) {
  bool allocated = false;
  bool aligned = false;
  bool caught = false;
  bool exhausted = false;
  volatile bool cleaned = false;
  try {
    auto values = std::unique_ptr<int[]>(new int[8]{});
    values[7] = 42;
    auto object = std::unique_ptr<AlignedProbe>(new AlignedProbe{19});
    aligned = reinterpret_cast<Address>(object.get()) % alignof(AlignedProbe) == 0 && object->value == 19;
    allocated = values[0] == 0 && values[7] == 42;
    raise_probe(cleaned);
  } catch (const ProbeError& error) {
    caught = error.code == 17;
  } catch (...) {
    caught = false;
  }
  try {
    volatile Size oversized = heap_size + 1;
    auto too_large = std::unique_ptr<unsigned char[]>(new unsigned char[oversized]);
    too_large[0] = 1;
  } catch (const std::bad_alloc&) {
    exhausted = true;
  }
  terminal.printf(allocated && aligned ? "C++ nativo: new[] e delete[] OK.\n"
                            : "C++ nativo: falha no teste do alocador.\n");
  terminal.printf(caught && cleaned ? "C++ nativo: throw, catch e destruicao de objetos OK.\n"
                                    : "C++ nativo: falha no teste de excecoes.\n");
  terminal.printf(exhausted ? "C++ nativo: falta de memoria gera std::bad_alloc.\n"
                            : "C++ nativo: falha ao detectar falta de memoria.\n");
  Size available = 0;
  for (Block* block = first; block; block = block->next) {
    if (block->available) {
      available += block->size;
    }
  }
  terminal.printf("Heap livre: ");
  print_size(terminal, available);
  terminal.printf(" bytes.\n");
}

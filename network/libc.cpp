#include <limits.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdlib.h>

namespace {

void append_char(char* buffer, size_t capacity, size_t& length, char value) {
  if (capacity != 0 && length + 1 < capacity) {
    buffer[length] = value;
  }
  ++length;
}

void append_string(char* buffer, size_t capacity, size_t& length,
                   const char* value) {
  if (!value) {
    value = "(null)";
  }
  while (*value) {
    append_char(buffer, capacity, length, *value++);
  }
}

void append_signed(char* buffer, size_t capacity, size_t& length, int value) {
  const bool negative = value < 0;
  unsigned int magnitude = static_cast<unsigned int>(value);
  if (negative) {
    magnitude = 0u - magnitude;
    append_char(buffer, capacity, length, '-');
  }
  char digits[10];
  unsigned int count = 0;
  do {
    digits[count++] = static_cast<char>('0' + magnitude % 10);
    magnitude /= 10;
  } while (magnitude != 0);
  while (count != 0) {
    append_char(buffer, capacity, length, digits[--count]);
  }
}

int digit_value(char value) {
  if (value >= '0' && value <= '9') {
    return value - '0';
  }
  if (value >= 'a' && value <= 'z') {
    return value - 'a' + 10;
  }
  if (value >= 'A' && value <= 'Z') {
    return value - 'A' + 10;
  }
  return -1;
}

} // namespace

extern "C" int snprintf(char* buffer, size_t capacity, const char* format, ...) {
  if (!format || (!buffer && capacity != 0)) {
    return -1;
  }

  size_t length = 0;
  va_list arguments;
  va_start(arguments, format);
  for (const char* cursor = format; *cursor; ++cursor) {
    if (*cursor != '%') {
      append_char(buffer, capacity, length, *cursor);
      continue;
    }

    ++cursor;
    if (*cursor == '%') {
      append_char(buffer, capacity, length, '%');
    } else if (*cursor == 's') {
      append_string(buffer, capacity, length, va_arg(arguments, const char*));
    } else if (*cursor == 'd' || *cursor == 'i') {
      append_signed(buffer, capacity, length, va_arg(arguments, int));
    } else {
      va_end(arguments);
      if (capacity != 0) {
        buffer[length < capacity ? length : capacity - 1] = '\0';
      }
      return -1;
    }
  }
  va_end(arguments);
  if (capacity != 0) {
    buffer[length < capacity ? length : capacity - 1] = '\0';
  }
  return length > INT_MAX ? -1 : static_cast<int>(length);
}

extern "C" long strtol(const char* text, char** end, int base) {
  const char* cursor = text;
  while (*cursor == ' ' || (*cursor >= '\t' && *cursor <= '\r')) {
    ++cursor;
  }
  const bool negative = *cursor == '-';
  if (*cursor == '-' || *cursor == '+') {
    ++cursor;
  }
  if (base == 0) {
    if (cursor[0] == '0' && (cursor[1] == 'x' || cursor[1] == 'X')) {
      base = 16;
      cursor += 2;
    } else {
      base = cursor[0] == '0' ? 8 : 10;
    }
  } else if (base == 16 && cursor[0] == '0' &&
             (cursor[1] == 'x' || cursor[1] == 'X')) {
    cursor += 2;
  }
  if (base < 2 || base > 36) {
    if (end) {
      *end = const_cast<char*>(text);
    }
    return 0;
  }

  const char* digits = cursor;
  unsigned long value = 0;
  const unsigned long limit = negative
      ? static_cast<unsigned long>(-(LONG_MIN + 1)) + 1
      : static_cast<unsigned long>(LONG_MAX);
  bool overflow = false;
  for (;;) {
    const int digit = digit_value(*cursor);
    if (digit < 0 || digit >= base) {
      break;
    }
    if (value > (limit - static_cast<unsigned long>(digit)) /
                    static_cast<unsigned long>(base)) {
      overflow = true;
      value = limit;
    } else if (!overflow) {
      value = value * static_cast<unsigned long>(base) +
              static_cast<unsigned long>(digit);
    }
    ++cursor;
  }
  if (cursor == digits) {
    if (end) {
      *end = const_cast<char*>(text);
    }
    return 0;
  }
  if (end) {
    *end = const_cast<char*>(cursor);
  }
  if (overflow) {
    return negative ? LONG_MIN : LONG_MAX;
  }
  if (!negative) {
    return static_cast<long>(value);
  }
  if (value == static_cast<unsigned long>(-(LONG_MIN + 1)) + 1) {
    return LONG_MIN;
  }
  return -static_cast<long>(value);
}

extern "C" char* strstr(const char* text, const char* pattern) {
  if (!text || !pattern) {
    return nullptr;
  }
  if (*pattern == '\0') {
    return const_cast<char*>(text);
  }
  for (const char* start = text; *start; ++start) {
    const char* left = start;
    const char* right = pattern;
    while (*left && *right && *left == *right) {
      ++left;
      ++right;
    }
    if (*right == '\0') {
      return const_cast<char*>(start);
    }
  }
  return nullptr;
}

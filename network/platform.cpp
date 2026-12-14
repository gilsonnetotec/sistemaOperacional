#include <stddef.h>
#include <stdint.h>
#include <time.h>

#include "mbedtls/entropy.h"
#include "mbedtls/platform_util.h"

extern "C" [[noreturn]] void abort() noexcept;

namespace {

uint8_t port_read8(uint16_t port) {
  uint8_t value;
  asm volatile("inb %1, %0" : "=a"(value) : "Nd"(port));
  return value;
}

void port_write8(uint16_t port, uint8_t value) {
  asm volatile("outb %0, %1" : : "a"(value), "Nd"(port));
}

uint8_t cmos_read(uint8_t index) {
  port_write8(0x70, static_cast<uint8_t>(index | 0x80));
  return port_read8(0x71);
}

uint8_t from_bcd(uint8_t value) {
  return static_cast<uint8_t>((value & 0x0f) + ((value >> 4) * 10));
}

struct RtcFields {
  uint8_t second;
  uint8_t minute;
  uint8_t hour;
  uint8_t day;
  uint8_t month;
  uint8_t year;
  uint8_t century;
  uint8_t status_b;
};

bool read_rtc_fields(RtcFields& fields) {
  for (unsigned int attempt = 0; attempt < 10000; ++attempt) {
    if ((cmos_read(0x0a) & 0x80) != 0) {
      continue;
    }

    fields.second = cmos_read(0x00);
    fields.minute = cmos_read(0x02);
    fields.hour = cmos_read(0x04);
    fields.day = cmos_read(0x07);
    fields.month = cmos_read(0x08);
    fields.year = cmos_read(0x09);
    fields.century = cmos_read(0x32);
    fields.status_b = cmos_read(0x0b);
    if ((cmos_read(0x0a) & 0x80) == 0 &&
        fields.second == cmos_read(0x00)) {
      return true;
    }
  }
  return false;
}

bool decode_rtc(RtcFields& fields) {
  if ((fields.status_b & 0x04) == 0) {
    fields.second = from_bcd(fields.second);
    fields.minute = from_bcd(fields.minute);
    fields.hour = static_cast<uint8_t>((fields.hour & 0x80) |
                                       from_bcd(fields.hour & 0x7f));
    fields.day = from_bcd(fields.day);
    fields.month = from_bcd(fields.month);
    fields.year = from_bcd(fields.year);
    if (fields.century != 0) {
      fields.century = from_bcd(fields.century);
    }
  }

  bool pm = (fields.hour & 0x80) != 0;
  fields.hour &= 0x7f;
  if ((fields.status_b & 0x02) == 0) {
    if (fields.hour == 12) {
      fields.hour = 0;
    }
    if (pm) {
      fields.hour = static_cast<uint8_t>(fields.hour + 12);
    }
  }

  return fields.second < 60 && fields.minute < 60 && fields.hour < 24 &&
         fields.day >= 1 && fields.day <= 31 &&
         fields.month >= 1 && fields.month <= 12;
}

bool leap_year(int year) {
  return year % 4 == 0 && (year % 100 != 0 || year % 400 == 0);
}

int64_t rtc_epoch() {
  RtcFields fields{};
  if (!read_rtc_fields(fields) || !decode_rtc(fields)) {
    return -1;
  }

  int year = fields.century >= 19 && fields.century <= 99
      ? fields.century * 100 + fields.year
      : 2000 + fields.year;
  if (year < 1970 || year > 9999) {
    return -1;
  }

  static constexpr uint8_t month_days[] = {
      31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
  int64_t days = 0;
  for (int current = 1970; current < year; ++current) {
    days += leap_year(current) ? 366 : 365;
  }
  for (unsigned int month = 1; month < fields.month; ++month) {
    days += month_days[month - 1];
    if (month == 2 && leap_year(year)) {
      ++days;
    }
  }
  days += fields.day - 1;
  return ((days * 24 + fields.hour) * 60 + fields.minute) * 60 +
         fields.second;
}

bool cpu_has_rdrand() {
  uint32_t eax = 1;
  uint32_t ebx;
  uint32_t ecx;
  uint32_t edx;
  asm volatile("cpuid"
               : "+a"(eax), "=b"(ebx), "=c"(ecx), "=d"(edx)
               :
               : "memory");
  return (ecx & (1u << 30)) != 0;
}

uint64_t read_tsc() {
  uint32_t low;
  uint32_t high;
  asm volatile("rdtsc" : "=a"(low), "=d"(high) : : "memory");
  return (static_cast<uint64_t>(high) << 32) | low;
}

struct MonotonicClock {
  uint64_t ticks_per_second = 0;
  uint64_t base_ticks = 0;
  uint64_t base_milliseconds = 0;
  bool ready = false;
};

MonotonicClock monotonic_clock;

uint64_t monotonic_milliseconds() {
  if (!monotonic_clock.ready) {
    return 0;
  }

  const uint64_t ticks = read_tsc();
  if (ticks < monotonic_clock.base_ticks) {
    return monotonic_clock.base_milliseconds;
  }
  const uint64_t elapsed = ticks - monotonic_clock.base_ticks;
  return monotonic_clock.base_milliseconds +
      (elapsed / monotonic_clock.ticks_per_second) * 1000 +
      ((elapsed % monotonic_clock.ticks_per_second) * 1000) /
          monotonic_clock.ticks_per_second;
}

bool rdrand64(uint64_t& value) {
  for (unsigned int attempt = 0; attempt < 10; ++attempt) {
    unsigned char success;
    asm volatile("rdrand %0; setc %1"
                 : "=&r"(value), "=qm"(success)
                 :
                 : "cc");
    if (success) {
      return true;
    }
  }
  return false;
}

} // namespace

extern "C" bool network_entropy_ready(void) {
  uint64_t value = 0;
  return cpu_has_rdrand() && rdrand64(value);
}

extern "C" uint32_t network_random(void) {
  uint64_t value = 0;
  if (cpu_has_rdrand() && rdrand64(value)) {
    return static_cast<uint32_t>(value);
  }
  return 0;
}

extern "C" int mbedtls_hardware_poll(void*, unsigned char* output, size_t length,
                                     size_t* output_length) {
  if (!output || !output_length || !cpu_has_rdrand()) {
    return MBEDTLS_ERR_ENTROPY_SOURCE_FAILED;
  }

  *output_length = 0;
  while (*output_length < length) {
    uint64_t value = 0;
    if (!rdrand64(value)) {
      return MBEDTLS_ERR_ENTROPY_SOURCE_FAILED;
    }
    for (unsigned int i = 0; i < sizeof(value) &&
         *output_length < length; ++i) {
      output[(*output_length)++] =
          static_cast<unsigned char>(value >> (i * 8));
    }
  }
  return 0;
}

extern "C" void mbedtls_platform_zeroize(void* buffer, size_t length) {
  auto* bytes = static_cast<volatile unsigned char*>(buffer);
  while (length != 0) {
    *bytes++ = 0;
    --length;
  }
}

extern "C" bool network_clock_initialize(void) {
  if (monotonic_clock.ready) {
    return true;
  }

  const int64_t initial_epoch = rtc_epoch();
  if (initial_epoch < 0) {
    return false;
  }
  int64_t start_epoch = initial_epoch;
  while (start_epoch <= initial_epoch) {
    asm volatile("pause");
    start_epoch = rtc_epoch();
    if (start_epoch < initial_epoch) {
      return false;
    }
  }

  const uint64_t start_ticks = read_tsc();
  int64_t end_epoch = start_epoch;
  while (end_epoch <= start_epoch) {
    asm volatile("pause");
    end_epoch = rtc_epoch();
    if (end_epoch < start_epoch) {
      return false;
    }
  }

  const uint64_t end_ticks = read_tsc();
  const uint64_t elapsed_seconds =
      static_cast<uint64_t>(end_epoch - start_epoch);
  if (end_ticks <= start_ticks || elapsed_seconds == 0) {
    return false;
  }

  monotonic_clock.ticks_per_second =
      (end_ticks - start_ticks) / elapsed_seconds;
  if (monotonic_clock.ticks_per_second == 0) {
    return false;
  }
  monotonic_clock.base_ticks = end_ticks;
  monotonic_clock.base_milliseconds =
      static_cast<uint64_t>(end_epoch) * 1000;
  monotonic_clock.ready = true;
  return true;
}

extern "C" uint32_t sys_now(void) {
  return static_cast<uint32_t>(monotonic_milliseconds());
}

extern "C" mbedtls_ms_time_t mbedtls_ms_time(void) {
  return static_cast<mbedtls_ms_time_t>(monotonic_milliseconds());
}

extern "C" time_t time(time_t* result) {
  const int64_t now = rtc_epoch();
  const time_t value = now < 0 ? static_cast<time_t>(-1)
                               : static_cast<time_t>(now);
  if (result) {
    *result = value;
  }
  return value;
}

extern "C" struct tm* gmtime_r(const time_t* value, struct tm* result) {
  if (!value || !result || *value < 0) {
    return nullptr;
  }

  int64_t remaining = *value;
  const int64_t days = remaining / 86400;
  result->tm_sec = static_cast<int>(remaining % 60);
  remaining /= 60;
  result->tm_min = static_cast<int>(remaining % 60);
  remaining /= 60;
  result->tm_hour = static_cast<int>(remaining % 24);

  int year = 1970;
  int64_t day_of_year = days;
  while (day_of_year >= (leap_year(year) ? 366 : 365)) {
    day_of_year -= leap_year(year) ? 366 : 365;
    ++year;
  }
  const int year_day = static_cast<int>(day_of_year);

  static constexpr uint8_t month_days[] = {
      31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
  unsigned int month = 0;
  while (month < 11) {
    unsigned int length = month_days[month];
    if (month == 1 && leap_year(year)) {
      ++length;
    }
    if (day_of_year < length) {
      break;
    }
    day_of_year -= length;
    ++month;
  }

  result->tm_mday = static_cast<int>(day_of_year) + 1;
  result->tm_mon = static_cast<int>(month);
  result->tm_year = year - 1900;
  result->tm_yday = year_day;
  result->tm_wday = static_cast<int>((days + 4) % 7);
  result->tm_isdst = 0;
  return result;
}

extern "C" [[noreturn]] void network_assert_fail(const char*) {
  abort();
}

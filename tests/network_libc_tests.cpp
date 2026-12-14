#include <assert.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void test_snprintf_http_request_format() {
  char buffer[64];
  const int length = snprintf(buffer, sizeof(buffer), "GET %s HTTP/1.1\r\n%s",
                              "/index.html", "Host: example.com\r\n");
  assert(length == static_cast<int>(strlen(buffer)));
  assert(strcmp(buffer, "GET /index.html HTTP/1.1\r\nHost: example.com\r\n") == 0);

  char truncated[5];
  assert(snprintf(truncated, sizeof(truncated), "%s", "network") == 7);
  assert(strcmp(truncated, "netw") == 0);
  assert(snprintf(nullptr, 0, "%s", "safe") == 4);
}

void test_strtol_bounds_and_end_pointer() {
  char* end = nullptr;
  assert(strtol("  -42tail", &end, 10) == -42);
  assert(strcmp(end, "tail") == 0);
  assert(strtol("0x2a", &end, 0) == 42);
  assert(*end == '\0');
  assert(strtol("999999999999999999999999", &end, 10) == LONG_MAX);
  assert(strtol("invalid", &end, 10) == 0);
  assert(end[0] == 'i');
}

void test_strstr_matches_substrings() {
  assert(strstr("lwip.example", ".example") != nullptr);
  assert(strstr("lwip.example", "missing") == nullptr);
  assert(strstr("lwip.example", "") != nullptr);
}

int main() {
  test_snprintf_http_request_format();
  test_strtol_bounds_and_end_pointer();
  test_strstr_matches_substrings();
}

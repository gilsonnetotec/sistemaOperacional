#ifndef GJTEC_LWIP_ARCH_CC_H
#define GJTEC_LWIP_ARCH_CC_H

#include <stddef.h>
#include <stdint.h>

#define BYTE_ORDER LITTLE_ENDIAN
#define LWIP_RAND() network_random()
#define LWIP_PLATFORM_DIAG(message) do { } while (0)
#define LWIP_PLATFORM_ASSERT(message) network_assert_fail(message)

#ifdef __cplusplus
extern "C" {
#endif

uint32_t network_random(void);
void network_assert_fail(const char* message) __attribute__((noreturn));

#ifdef __cplusplus
}
#endif

#endif

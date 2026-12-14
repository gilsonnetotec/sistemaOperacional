# Third-party components

The network stack vendors these upstream components:

- lwIP `STABLE-2_2_1_RELEASE` (BSD-3-Clause): https://github.com/lwip-tcpip/lwip
- Mbed TLS `mbedtls-3.6.8` (Apache-2.0 OR GPL-2.0-or-later):
  https://github.com/Mbed-TLS/mbedtls
- curl CA bundle, generated from Mozilla's root store (MPL-2.0):
  https://curl.se/ca/cacert.pem

The upstream license files are retained beside each vendored source tree. The
lwIP TLS adapter and HTTP client are locally adapted for Mbed TLS 3.x and
hostname verification. The freestanding Mbed TLS configuration enables TLS
1.2, certificate validation and the hardware entropy source, and excludes
platform file/network I/O and SIMD crypto that the kernel cannot safely use.
Do not remove the required server-name check or reduce TLS certificate
verification to an optional mode.

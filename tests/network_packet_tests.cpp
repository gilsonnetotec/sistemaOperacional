#include "../network/packet_filter.hpp"

#include <assert.h>
#include <stddef.h>
#include <stdint.h>

namespace {

constexpr uint8_t local_mac[6] = {0x52, 0x54, 0x00, 0x12, 0x34, 0x56};
constexpr uint8_t gateway_mac[6] = {0x52, 0x54, 0x00, 0xaa, 0xbb, 0xcc};
constexpr uint8_t local_ip[4] = {10, 0, 2, 15};
constexpr uint8_t gateway_ip[4] = {10, 0, 2, 2};
constexpr uint8_t netmask[4] = {255, 255, 255, 0};
constexpr uint8_t remote_ip[4] = {1, 1, 1, 1};
constexpr uint8_t dns_ip[4] = {10, 0, 2, 3};
constexpr uint8_t other_ip[4] = {198, 51, 100, 1};

uint32_t sum_words(const uint8_t* bytes, size_t length, uint32_t sum = 0) {
  for (size_t i = 0; i + 1 < length; i += 2) {
    sum += static_cast<uint16_t>((bytes[i] << 8) | bytes[i + 1]);
  }
  if ((length & 1u) != 0) {
    sum += static_cast<uint16_t>(bytes[length - 1] << 8);
  }
  return sum;
}

uint16_t finish_checksum(uint32_t sum) {
  while (sum >> 16) {
    sum = (sum & 0xffffu) + (sum >> 16);
  }
  return static_cast<uint16_t>(~sum);
}

void write_be16(uint8_t* bytes, uint16_t value) {
  bytes[0] = static_cast<uint8_t>(value >> 8);
  bytes[1] = static_cast<uint8_t>(value);
}

void make_ipv4(uint8_t* ip, uint8_t protocol, const uint8_t source[4],
               const uint8_t destination[4], uint16_t payload_length,
               uint16_t fragment = 0) {
  ip[0] = 0x45;
  ip[1] = 0;
  write_be16(ip + 2, static_cast<uint16_t>(20 + payload_length));
  write_be16(ip + 4, 1);
  write_be16(ip + 6, fragment);
  ip[8] = 64;
  ip[9] = protocol;
  ip[10] = ip[11] = 0;
  for (unsigned int i = 0; i < 4; ++i) {
    ip[12 + i] = source[i];
    ip[16 + i] = destination[i];
  }
  write_be16(ip + 10, finish_checksum(sum_words(ip, 20)));
}

size_t make_tcp(uint8_t* frame, bool ingress, const uint8_t source[4],
                const uint8_t destination[4], uint16_t source_port,
                uint16_t destination_port, uint8_t flags, uint16_t fragment = 0) {
  const size_t length = 14 + 20 + 20;
  for (unsigned int i = 0; i < 6; ++i) {
    frame[i] = ingress ? local_mac[i] : gateway_mac[i];
    frame[6 + i] = ingress ? gateway_mac[i] : local_mac[i];
  }
  write_be16(frame + 12, 0x0800);
  uint8_t* ip = frame + 14;
  make_ipv4(ip, 6, source, destination, 20, fragment);
  uint8_t* tcp = ip + 20;
  write_be16(tcp, source_port);
  write_be16(tcp + 2, destination_port);
  tcp[4] = tcp[5] = tcp[6] = tcp[7] = 0;
  tcp[12] = 0x50;
  tcp[13] = flags;
  write_be16(tcp + 14, 4096);
  tcp[16] = tcp[17] = 0;
  tcp[18] = tcp[19] = 0;
  uint32_t pseudo = sum_words(ip + 12, 8);
  pseudo += 6;
  pseudo += 20;
  write_be16(tcp + 16, finish_checksum(sum_words(tcp, 20, pseudo)));
  return length;
}

size_t make_udp(uint8_t* frame, bool ingress, const uint8_t source[4],
                const uint8_t destination[4], uint16_t source_port,
                uint16_t destination_port) {
  const size_t length = 14 + 20 + 8;
  for (unsigned int i = 0; i < 6; ++i) {
    frame[i] = ingress ? local_mac[i] : gateway_mac[i];
    frame[6 + i] = ingress ? gateway_mac[i] : local_mac[i];
  }
  write_be16(frame + 12, 0x0800);
  uint8_t* ip = frame + 14;
  make_ipv4(ip, 17, source, destination, 8);
  uint8_t* udp = ip + 20;
  write_be16(udp, source_port);
  write_be16(udp + 2, destination_port);
  write_be16(udp + 4, 8);
  write_be16(udp + 6, 0);
  return length;
}

void configure_filter(Network::PacketFilter& filter) {
  filter.set_interface(local_mac, local_ip, netmask, gateway_ip);
}

void test_stateful_tcp_and_default_deny() {
  Network::PacketFilter filter;
  configure_filter(filter);
  uint8_t frame[64]{};
  size_t length = make_tcp(frame, false, local_ip, remote_ip, 40000, 443, 0x02);
  assert(filter.evaluate(Firewall::Direction::egress, frame, length, 1000) ==
         Firewall::Verdict::accept);

  length = make_tcp(frame, true, remote_ip, local_ip, 443, 40000, 0x12);
  assert(filter.evaluate(Firewall::Direction::ingress, frame, length, 1100) ==
         Firewall::Verdict::accept);

  Network::PacketFilter unsolicited;
  configure_filter(unsolicited);
  length = make_tcp(frame, true, remote_ip, local_ip, 443, 40000, 0x12);
  assert(unsolicited.evaluate(Firewall::Direction::ingress, frame, length, 1100) ==
         Firewall::Verdict::drop);
}

void test_dns_response_must_match_query() {
  Network::PacketFilter filter;
  configure_filter(filter);
  uint8_t frame[64]{};
  size_t length = make_udp(frame, false, local_ip, dns_ip, 53000, 53);
  assert(filter.evaluate(Firewall::Direction::egress, frame, length, 1000) ==
         Firewall::Verdict::accept);

  length = make_udp(frame, true, dns_ip, local_ip, 53, 53000);
  assert(filter.evaluate(Firewall::Direction::ingress, frame, length, 1100) ==
         Firewall::Verdict::accept);
  length = make_udp(frame, true, other_ip, local_ip, 53, 53000);
  assert(filter.evaluate(Firewall::Direction::ingress, frame, length, 1200) ==
         Firewall::Verdict::drop);
}

void test_bad_checksums_fragments_and_unapproved_ports_drop() {
  Network::PacketFilter filter;
  configure_filter(filter);
  uint8_t frame[64]{};
  size_t length = make_tcp(frame, false, local_ip, remote_ip, 40000, 22, 0x02);
  assert(filter.evaluate(Firewall::Direction::egress, frame, length, 1000) ==
         Firewall::Verdict::drop);

  length = make_tcp(frame, false, local_ip, remote_ip, 40000, 443, 0x02,
                    0x2000);
  assert(filter.evaluate(Firewall::Direction::egress, frame, length, 1000) ==
         Firewall::Verdict::drop);

  length = make_tcp(frame, false, local_ip, remote_ip, 40000, 443, 0x02);
  frame[14 + 10] ^= 0x01;
  assert(filter.evaluate(Firewall::Direction::egress, frame, length, 1000) ==
         Firewall::Verdict::drop);

  length = make_tcp(frame, false, local_ip, remote_ip, 40000, 443, 0x02);
  frame[14 + 20 + 16] ^= 0x01;
  assert(filter.evaluate(Firewall::Direction::egress, frame, length, 1000) ==
         Firewall::Verdict::drop);
}

size_t make_arp(uint8_t* frame, bool ingress, uint16_t operation,
                const uint8_t sender_ip[4], const uint8_t target_ip[4],
                const uint8_t target_mac[6]) {
  for (unsigned int i = 0; i < 6; ++i) {
    frame[i] = ingress ? local_mac[i] :
        (operation == 1 ? 0xff : gateway_mac[i]);
    frame[6 + i] = ingress ? gateway_mac[i] : local_mac[i];
  }
  write_be16(frame + 12, 0x0806);
  write_be16(frame + 14, 1);
  write_be16(frame + 16, 0x0800);
  frame[18] = 6;
  frame[19] = 4;
  write_be16(frame + 20, operation);
  for (unsigned int i = 0; i < 6; ++i) {
    frame[22 + i] = ingress ? gateway_mac[i] : local_mac[i];
    frame[32 + i] = target_mac[i];
  }
  for (unsigned int i = 0; i < 4; ++i) {
    frame[28 + i] = sender_ip[i];
    frame[38 + i] = target_ip[i];
  }
  return 14 + 28;
}

void test_arp_is_limited_to_local_subnet_and_gateway() {
  Network::PacketFilter filter;
  configure_filter(filter);
  uint8_t frame[64]{};
  constexpr uint8_t zero_mac[6]{};
  size_t length = make_arp(frame, false, 1, local_ip, gateway_ip, zero_mac);
  assert(filter.evaluate(Firewall::Direction::egress, frame, length, 1000) ==
         Firewall::Verdict::accept);

  length = make_arp(frame, false, 1, local_ip, remote_ip, zero_mac);
  assert(filter.evaluate(Firewall::Direction::egress, frame, length, 1000) ==
         Firewall::Verdict::drop);

  Network::PacketFilter unsolicited;
  configure_filter(unsolicited);
  length = make_arp(frame, true, 2, gateway_ip, local_ip, local_mac);
  assert(unsolicited.evaluate(Firewall::Direction::ingress, frame, length,
                              1000) == Firewall::Verdict::drop);

  length = make_arp(frame, false, 1, local_ip, gateway_ip, zero_mac);
  assert(filter.evaluate(Firewall::Direction::egress, frame, length, 1000) ==
         Firewall::Verdict::accept);
  length = make_arp(frame, true, 2, gateway_ip, local_ip, local_mac);
  assert(filter.evaluate(Firewall::Direction::ingress, frame, length, 1100) ==
         Firewall::Verdict::accept);

  length = make_arp(frame, false, 1, local_ip, dns_ip, zero_mac);
  assert(filter.evaluate(Firewall::Direction::egress, frame, length, 1200) ==
         Firewall::Verdict::accept);
  length = make_arp(frame, true, 2, dns_ip, local_ip, local_mac);
  assert(filter.evaluate(Firewall::Direction::ingress, frame, length, 1300) ==
         Firewall::Verdict::accept);

  length = make_arp(frame, true, 2, other_ip, local_ip, local_mac);
  assert(filter.evaluate(Firewall::Direction::ingress, frame, length, 1400) ==
         Firewall::Verdict::drop);

  Network::PacketFilter expired_request;
  configure_filter(expired_request);
  length = make_arp(frame, false, 1, local_ip, gateway_ip, zero_mac);
  assert(expired_request.evaluate(Firewall::Direction::egress, frame, length,
                                  1000) == Firewall::Verdict::accept);
  length = make_arp(frame, true, 2, gateway_ip, local_ip, local_mac);
  assert(expired_request.evaluate(Firewall::Direction::ingress, frame, length,
                                  7000) == Firewall::Verdict::drop);
}

void test_dhcp_address_conflict_probe_is_stateful() {
  Network::PacketFilter filter;
  constexpr uint8_t zero_ip[4]{};
  constexpr uint8_t zero_mac[6]{};
  filter.set_interface(local_mac, zero_ip, zero_ip, zero_ip);

  uint8_t frame[64]{};
  size_t length =
      make_arp(frame, true, 2, local_ip, zero_ip, local_mac);
  assert(filter.evaluate(Firewall::Direction::ingress, frame, length, 1000) ==
         Firewall::Verdict::drop);

  length = make_arp(frame, false, 1, zero_ip, local_ip, zero_mac);
  assert(filter.evaluate(Firewall::Direction::egress, frame, length, 1000) ==
         Firewall::Verdict::accept);

  length = make_arp(frame, true, 1, zero_ip, local_ip, zero_mac);
  for (unsigned int i = 0; i < 6; ++i) {
    frame[i] = 0xff;
  }
  assert(filter.evaluate(Firewall::Direction::ingress, frame, length, 1050) ==
         Firewall::Verdict::accept);

  length = make_arp(frame, true, 2, local_ip, zero_ip, local_mac);
  assert(filter.evaluate(Firewall::Direction::ingress, frame, length, 1100) ==
         Firewall::Verdict::accept);

  length = make_arp(frame, false, 1, zero_ip, zero_ip, zero_mac);
  assert(filter.evaluate(Firewall::Direction::egress, frame, length, 1200) ==
         Firewall::Verdict::drop);

  Network::PacketFilter expired_probe;
  expired_probe.set_interface(local_mac, zero_ip, zero_ip, zero_ip);
  length = make_arp(frame, false, 1, zero_ip, local_ip, zero_mac);
  assert(expired_probe.evaluate(Firewall::Direction::egress, frame, length,
                                1000) == Firewall::Verdict::accept);
  length = make_arp(frame, true, 2, local_ip, zero_ip, local_mac);
  assert(expired_probe.evaluate(Firewall::Direction::ingress, frame, length,
                                7000) == Firewall::Verdict::drop);
}

} // namespace

int main() {
  test_stateful_tcp_and_default_deny();
  test_dns_response_must_match_query();
  test_bad_checksums_fragments_and_unapproved_ports_drop();
  test_arp_is_limited_to_local_subnet_and_gateway();
  test_dhcp_address_conflict_probe_is_stateful();
}

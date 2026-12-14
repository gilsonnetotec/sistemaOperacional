#include "../firewall.hpp"

#include <assert.h>

namespace {

Firewall::Address ipv4(uint8_t a, uint8_t b, uint8_t c, uint8_t d) {
  Firewall::Address address{};
  address.family = Firewall::IpFamily::ipv4;
  address.bytes[0] = a;
  address.bytes[1] = b;
  address.bytes[2] = c;
  address.bytes[3] = d;
  return address;
}

Firewall::AddressMatch ipv4_match(uint8_t a, uint8_t b, uint8_t c, uint8_t d,
                                  uint8_t prefix) {
  Firewall::AddressMatch match{};
  match.family = Firewall::IpFamily::ipv4;
  match.prefix_bits = prefix;
  match.bytes[0] = a;
  match.bytes[1] = b;
  match.bytes[2] = c;
  match.bytes[3] = d;
  return match;
}

Firewall::Rule allow_https() {
  Firewall::Rule rule{};
  rule.direction = Firewall::Direction::ingress;
  rule.action = Firewall::Action::allow;
  rule.protocol = Firewall::Protocol::tcp;
  rule.destination = ipv4_match(203, 0, 113, 10, 32);
  rule.match_destination_port = true;
  rule.destination_port_first = 443;
  rule.destination_port_last = 443;
  return rule;
}

Firewall::Packet https_packet() {
  Firewall::Packet packet{};
  packet.direction = Firewall::Direction::ingress;
  packet.protocol = Firewall::Protocol::tcp;
  packet.source = ipv4(198, 51, 100, 25);
  packet.destination = ipv4(203, 0, 113, 10);
  packet.source_port = 49152;
  packet.destination_port = 443;
  packet.headers_valid = true;
  packet.has_ports = true;
  return packet;
}

void test_default_deny_and_rule_matching() {
  Firewall::Policy policy;
  Firewall::Packet packet = https_packet();

  assert(policy.evaluate(packet) == Firewall::Verdict::drop);
  assert(policy.add_rule(allow_https()));
  assert(policy.evaluate(packet) == Firewall::Verdict::accept);

  packet.destination_port = 80;
  assert(policy.evaluate(packet) == Firewall::Verdict::drop);
  packet.destination_port = 443;
  packet.direction = Firewall::Direction::egress;
  assert(policy.evaluate(packet) == Firewall::Verdict::drop);

  Firewall::Policy ordered_policy;
  Firewall::Rule deny = allow_https();
  deny.action = Firewall::Action::deny;
  assert(ordered_policy.add_rule(deny));
  assert(ordered_policy.add_rule(allow_https()));
  assert(ordered_policy.evaluate(https_packet()) == Firewall::Verdict::drop);
}

void test_malformed_and_fragmented_packets_fail_closed() {
  Firewall::Policy policy;
  Firewall::Rule allow_all_tcp{};
  allow_all_tcp.action = Firewall::Action::allow;
  allow_all_tcp.protocol = Firewall::Protocol::tcp;
  assert(policy.add_rule(allow_all_tcp));

  Firewall::Packet packet = https_packet();
  packet.headers_valid = false;
  assert(policy.evaluate(packet) == Firewall::Verdict::drop);
  packet.headers_valid = true;
  packet.fragmented = true;
  assert(policy.evaluate(packet) == Firewall::Verdict::drop);
  packet.fragmented = false;
  packet.has_ports = false;
  assert(policy.evaluate(packet) == Firewall::Verdict::drop);
}

void test_rule_validation_and_capacity() {
  Firewall::Policy policy;
  Firewall::Rule invalid = allow_https();
  invalid.destination.prefix_bits = 33;
  assert(!policy.add_rule(invalid));
  assert(policy.rule_count() == 0);

  const Firewall::Rule deny_all_ingress{};
  for (unsigned int i = 0; i < Firewall::Policy::rule_capacity; ++i) {
    assert(policy.add_rule(deny_all_ingress));
  }
  assert(!policy.add_rule(deny_all_ingress));
  assert(policy.rule_count() == Firewall::Policy::rule_capacity);
}

void test_ipv6_prefix_match() {
  Firewall::Policy policy;
  Firewall::Rule rule{};
  rule.action = Firewall::Action::allow;
  rule.protocol = Firewall::Protocol::udp;
  rule.destination.family = Firewall::IpFamily::ipv6;
  rule.destination.prefix_bits = 32;
  rule.destination.bytes[0] = 0x20;
  rule.destination.bytes[1] = 0x01;
  rule.destination.bytes[2] = 0x0d;
  rule.destination.bytes[3] = 0xb8;
  assert(policy.add_rule(rule));

  Firewall::Packet packet{};
  packet.protocol = Firewall::Protocol::udp;
  packet.source.family = Firewall::IpFamily::ipv6;
  packet.destination.family = Firewall::IpFamily::ipv6;
  packet.destination.bytes[0] = 0x20;
  packet.destination.bytes[1] = 0x01;
  packet.destination.bytes[2] = 0x0d;
  packet.destination.bytes[3] = 0xb8;
  packet.headers_valid = true;
  packet.has_ports = true;
  assert(policy.evaluate(packet) == Firewall::Verdict::accept);

  packet.destination.bytes[3] = 0xb9;
  assert(policy.evaluate(packet) == Firewall::Verdict::drop);
}

void test_stateful_policy_rejects_unsolicited_ingress() {
  Firewall::Policy policy;
  Firewall::Rule allow_web{};
  allow_web.direction = Firewall::Direction::egress;
  allow_web.action = Firewall::Action::allow;
  allow_web.protocol = Firewall::Protocol::tcp;
  allow_web.match_destination_port = true;
  allow_web.destination_port_first = 443;
  allow_web.destination_port_last = 443;
  assert(policy.add_rule(allow_web));

  Firewall::StatefulPolicy stateful(policy);
  Firewall::Packet outbound = https_packet();
  outbound.direction = Firewall::Direction::egress;
  outbound.tcp_flags = 0x02;
  assert(stateful.evaluate(outbound, 1000) == Firewall::Verdict::accept);

  Firewall::Packet inbound = outbound;
  inbound.direction = Firewall::Direction::ingress;
  inbound.source = outbound.destination;
  inbound.destination = outbound.source;
  inbound.source_port = outbound.destination_port;
  inbound.destination_port = outbound.source_port;
  inbound.tcp_flags = 0x12;
  assert(stateful.evaluate(inbound, 1100) == Firewall::Verdict::accept);

  inbound.source_port = 80;
  assert(stateful.evaluate(inbound, 1200) == Firewall::Verdict::drop);
  inbound.source_port = 443;
  inbound.tcp_flags = 0x02;
  assert(stateful.evaluate(inbound, 1300) == Firewall::Verdict::drop);
  inbound.tcp_flags = 0x12;
  assert(stateful.evaluate(inbound, 302000) == Firewall::Verdict::drop);
}

void test_stateful_udp_and_icmp_replies() {
  Firewall::Policy policy;
  Firewall::Rule allow_dns{};
  allow_dns.direction = Firewall::Direction::egress;
  allow_dns.action = Firewall::Action::allow;
  allow_dns.protocol = Firewall::Protocol::udp;
  allow_dns.match_destination_port = true;
  allow_dns.destination_port_first = 53;
  allow_dns.destination_port_last = 53;
  assert(policy.add_rule(allow_dns));

  Firewall::Rule allow_ping{};
  allow_ping.direction = Firewall::Direction::egress;
  allow_ping.action = Firewall::Action::allow;
  allow_ping.protocol = Firewall::Protocol::icmp;
  assert(policy.add_rule(allow_ping));

  Firewall::StatefulPolicy stateful(policy);
  Firewall::Packet dns{};
  dns.direction = Firewall::Direction::egress;
  dns.protocol = Firewall::Protocol::udp;
  dns.source = ipv4(10, 0, 2, 15);
  dns.destination = ipv4(10, 0, 2, 3);
  dns.source_port = 53000;
  dns.destination_port = 53;
  dns.headers_valid = true;
  dns.has_ports = true;
  assert(stateful.evaluate(dns, 1000) == Firewall::Verdict::accept);

  Firewall::Packet dns_reply = dns;
  dns_reply.direction = Firewall::Direction::ingress;
  dns_reply.source = dns.destination;
  dns_reply.destination = dns.source;
  dns_reply.source_port = dns.destination_port;
  dns_reply.destination_port = dns.source_port;
  assert(stateful.evaluate(dns_reply, 1100) == Firewall::Verdict::accept);
  dns_reply.source = ipv4(198, 51, 100, 1);
  assert(stateful.evaluate(dns_reply, 1200) == Firewall::Verdict::drop);

  Firewall::Packet echo{};
  echo.direction = Firewall::Direction::egress;
  echo.protocol = Firewall::Protocol::icmp;
  echo.source = ipv4(10, 0, 2, 15);
  echo.destination = ipv4(1, 1, 1, 1);
  echo.headers_valid = true;
  echo.icmp_type = 8;
  echo.icmp_identifier = 7;
  echo.icmp_sequence = 1;
  assert(stateful.evaluate(echo, 2000) == Firewall::Verdict::accept);

  Firewall::Packet reply = echo;
  reply.direction = Firewall::Direction::ingress;
  reply.source = echo.destination;
  reply.destination = echo.source;
  reply.icmp_type = 0;
  assert(stateful.evaluate(reply, 2100) == Firewall::Verdict::accept);
  reply.icmp_sequence = 2;
  assert(stateful.evaluate(reply, 2200) == Firewall::Verdict::drop);
}

} // namespace

int main() {
  test_default_deny_and_rule_matching();
  test_malformed_and_fragmented_packets_fail_closed();
  test_rule_validation_and_capacity();
  test_ipv6_prefix_match();
  test_stateful_policy_rejects_unsolicited_ingress();
  test_stateful_udp_and_icmp_replies();
}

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

} // namespace

int main() {
  test_default_deny_and_rule_matching();
  test_malformed_and_fragmented_packets_fail_closed();
  test_rule_validation_and_capacity();
  test_ipv6_prefix_match();
}

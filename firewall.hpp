#pragma once

#include <stdint.h>

namespace Firewall {

enum class Action : uint8_t { deny, allow };
enum class Direction : uint8_t { ingress, egress };
enum class IpFamily : uint8_t { any = 0, ipv4 = 4, ipv6 = 6 };
enum class Protocol : uint8_t { any = 0, icmp = 1, tcp = 6, udp = 17, icmpv6 = 58 };
enum class Verdict : uint8_t { drop, accept };

// IPv4 uses bytes 0..3; IPv6 uses all 16 bytes. Both use network byte order.
struct Address {
  IpFamily family = IpFamily::any;
  uint8_t bytes[16]{};
};

struct AddressMatch {
  IpFamily family = IpFamily::any;
  uint8_t prefix_bits = 0;
  uint8_t bytes[16]{};
};

struct Packet {
  Direction direction = Direction::ingress;
  Protocol protocol = Protocol::any;
  Address source{};
  Address destination{};
  uint16_t source_port = 0;
  uint16_t destination_port = 0;
  // Set only after the network stack validates header lengths and checksums.
  bool headers_valid = false;
  bool has_ports = false;
  bool fragmented = false;
};

struct Rule {
  Direction direction = Direction::ingress;
  Action action = Action::deny;
  Protocol protocol = Protocol::any;
  AddressMatch source{};
  AddressMatch destination{};
  uint16_t source_port_first = 0;
  uint16_t source_port_last = 0;
  uint16_t destination_port_first = 0;
  uint16_t destination_port_last = 0;
  bool match_source_port = false;
  bool match_destination_port = false;
};

class Policy {
public:
  static constexpr unsigned int rule_capacity = 32;

private:
  Rule rules_[rule_capacity]{};
  unsigned int rule_count_ = 0;

  static bool valid_family(IpFamily family) {
    return family == IpFamily::ipv4 || family == IpFamily::ipv6;
  }

  static bool valid_direction(Direction direction) {
    return direction == Direction::ingress || direction == Direction::egress;
  }

  static bool valid_protocol(Protocol protocol) {
    return protocol == Protocol::any || protocol == Protocol::icmp ||
           protocol == Protocol::tcp || protocol == Protocol::udp ||
           protocol == Protocol::icmpv6;
  }

  static bool valid_selector(const AddressMatch& selector) {
    if (selector.family == IpFamily::any) {
      return selector.prefix_bits == 0;
    }
    if (selector.family == IpFamily::ipv4) {
      if (selector.prefix_bits > 32) {
        return false;
      }
      for (unsigned int i = 4; i < sizeof(selector.bytes); ++i) {
        if (selector.bytes[i] != 0) {
          return false;
        }
      }
      return true;
    }
    return selector.family == IpFamily::ipv6 && selector.prefix_bits <= 128;
  }

  static bool valid_address(const Address& address) {
    if (!valid_family(address.family)) {
      return false;
    }
    if (address.family == IpFamily::ipv4) {
      for (unsigned int i = 4; i < sizeof(address.bytes); ++i) {
        if (address.bytes[i] != 0) {
          return false;
        }
      }
    }
    return true;
  }

  static bool valid_rule(const Rule& rule) {
    if (!valid_direction(rule.direction) ||
        (rule.action != Action::deny && rule.action != Action::allow) ||
        !valid_protocol(rule.protocol) ||
        !valid_selector(rule.source) ||
        !valid_selector(rule.destination)) {
      return false;
    }

    const bool uses_ports = rule.match_source_port || rule.match_destination_port;
    if (uses_ports && rule.protocol != Protocol::any &&
        rule.protocol != Protocol::tcp && rule.protocol != Protocol::udp) {
      return false;
    }
    if ((rule.match_source_port && rule.source_port_first > rule.source_port_last) ||
        (rule.match_destination_port &&
         rule.destination_port_first > rule.destination_port_last)) {
      return false;
    }
    if (rule.protocol == Protocol::icmp &&
        (rule.source.family == IpFamily::ipv6 ||
         rule.destination.family == IpFamily::ipv6)) {
      return false;
    }
    if (rule.protocol == Protocol::icmpv6 &&
        (rule.source.family == IpFamily::ipv4 ||
         rule.destination.family == IpFamily::ipv4)) {
      return false;
    }
    return true;
  }

  static bool valid_packet(const Packet& packet) {
    if (!valid_direction(packet.direction) || !packet.headers_valid ||
        packet.fragmented || !valid_address(packet.source) ||
        !valid_address(packet.destination) ||
        packet.source.family != packet.destination.family) {
      return false;
    }

    switch (packet.protocol) {
      case Protocol::tcp:
      case Protocol::udp:
        return packet.has_ports;
      case Protocol::icmp:
        return packet.source.family == IpFamily::ipv4 && !packet.has_ports;
      case Protocol::icmpv6:
        return packet.source.family == IpFamily::ipv6 && !packet.has_ports;
      default:
        return false;
    }
  }

  static bool address_matches(const AddressMatch& selector, const Address& address) {
    if (selector.family == IpFamily::any) {
      return true;
    }
    if (selector.family != address.family) {
      return false;
    }

    unsigned int bits = selector.prefix_bits;
    unsigned int index = 0;
    while (bits >= 8) {
      if (selector.bytes[index] != address.bytes[index]) {
        return false;
      }
      ++index;
      bits -= 8;
    }
    if (bits != 0) {
      const uint8_t mask = static_cast<uint8_t>(0xffu << (8 - bits));
      if ((selector.bytes[index] & mask) != (address.bytes[index] & mask)) {
        return false;
      }
    }
    return true;
  }

  static bool port_matches(uint16_t port, uint16_t first, uint16_t last) {
    return port >= first && port <= last;
  }

  static bool matches(const Rule& rule, const Packet& packet) {
    if (rule.direction != packet.direction ||
        (rule.protocol != Protocol::any && rule.protocol != packet.protocol) ||
        !address_matches(rule.source, packet.source) ||
        !address_matches(rule.destination, packet.destination)) {
      return false;
    }
    if ((rule.match_source_port || rule.match_destination_port) &&
        !packet.has_ports) {
      return false;
    }
    if (rule.match_source_port &&
        !port_matches(packet.source_port, rule.source_port_first,
                      rule.source_port_last)) {
      return false;
    }
    if (rule.match_destination_port &&
        !port_matches(packet.destination_port, rule.destination_port_first,
                      rule.destination_port_last)) {
      return false;
    }
    return true;
  }

public:
  bool add_rule(const Rule& rule) {
    if (rule_count_ == rule_capacity || !valid_rule(rule)) {
      return false;
    }
    rules_[rule_count_++] = rule;
    return true;
  }

  void clear() {
    rule_count_ = 0;
  }

  unsigned int rule_count() const {
    return rule_count_;
  }

  Verdict evaluate(const Packet& packet) const {
    if (!valid_packet(packet)) {
      return Verdict::drop;
    }
    for (unsigned int i = 0; i < rule_count_; ++i) {
      if (matches(rules_[i], packet)) {
        return rules_[i].action == Action::allow ? Verdict::accept : Verdict::drop;
      }
    }
    return Verdict::drop;
  }
};

} // namespace Firewall

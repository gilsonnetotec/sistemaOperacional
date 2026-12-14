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
  uint8_t tcp_flags = 0;
  uint8_t icmp_type = 0;
  uint16_t icmp_identifier = 0;
  uint16_t icmp_sequence = 0;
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

  static bool is_valid(const Packet& packet) {
    return valid_packet(packet);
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

class StatefulPolicy {
public:
  static constexpr unsigned int flow_capacity = 16;

private:
  struct Flow {
    Packet packet{};
    uint32_t expires_at = 0;
    bool active = false;
  };

  const Policy& policy_;
  Flow flows_[flow_capacity]{};
  uint32_t dhcp_expires_at_ = 0;
  bool dhcp_request_active_ = false;

  static bool expired(uint32_t now, uint32_t deadline) {
    return static_cast<int32_t>(now - deadline) >= 0;
  }

  static bool same_address(const Address& left, const Address& right) {
    if (left.family != right.family) {
      return false;
    }
    for (unsigned int i = 0; i < sizeof(left.bytes); ++i) {
      if (left.bytes[i] != right.bytes[i]) {
        return false;
      }
    }
    return true;
  }

  static bool same_outbound_flow(const Packet& flow, const Packet& packet) {
    if (flow.protocol != packet.protocol ||
        !same_address(flow.source, packet.source) ||
        !same_address(flow.destination, packet.destination)) {
      return false;
    }
    if (flow.has_ports) {
      return packet.has_ports && flow.source_port == packet.source_port &&
             flow.destination_port == packet.destination_port;
    }
    return flow.icmp_identifier == packet.icmp_identifier &&
           flow.icmp_sequence == packet.icmp_sequence;
  }

  static bool is_reverse_flow(const Packet& flow, const Packet& packet) {
    if (flow.protocol != packet.protocol ||
        !same_address(flow.source, packet.destination) ||
        !same_address(flow.destination, packet.source)) {
      return false;
    }
    if (flow.has_ports) {
      if (!packet.has_ports || flow.source_port != packet.destination_port ||
          flow.destination_port != packet.source_port) {
        return false;
      }
      if (packet.protocol == Protocol::tcp &&
          (packet.tcp_flags & 0x02u) != 0 &&
          (packet.tcp_flags & 0x10u) == 0) {
        return false;
      }
      return true;
    }
    return packet.protocol == Protocol::icmp && flow.icmp_type == 8 &&
           packet.icmp_type == 0 &&
           flow.icmp_identifier == packet.icmp_identifier &&
           flow.icmp_sequence == packet.icmp_sequence;
  }

  bool remember(const Packet& packet, uint32_t now, uint32_t lifetime) {
    Flow* available = nullptr;
    for (Flow& flow : flows_) {
      if (flow.active && !expired(now, flow.expires_at)) {
        if (same_outbound_flow(flow.packet, packet)) {
          flow.expires_at = now + lifetime;
          return true;
        }
      } else if (!available) {
        available = &flow;
      }
    }
    if (!available) {
      return false;
    }
    available->packet = packet;
    available->expires_at = now + lifetime;
    available->active = true;
    return true;
  }

public:
  explicit StatefulPolicy(const Policy& policy) : policy_(policy) {}

  Verdict evaluate(const Packet& packet, uint32_t now) {
    if (!Policy::is_valid(packet) ||
        (packet.direction == Direction::egress &&
         policy_.evaluate(packet) == Verdict::drop)) {
      return Verdict::drop;
    }

    if (packet.direction == Direction::egress) {
      if (packet.protocol == Protocol::udp) {
        if (packet.source_port == 68 && packet.destination_port == 67) {
          dhcp_request_active_ = true;
          dhcp_expires_at_ = now + 30000;
        }
        return remember(packet, now, 30000) ? Verdict::accept : Verdict::drop;
      }
      if (packet.protocol == Protocol::tcp) {
        constexpr uint8_t syn = 0x02;
        constexpr uint8_t ack = 0x10;
        const bool opening = (packet.tcp_flags & syn) != 0 &&
                             (packet.tcp_flags & ack) == 0;
        bool known = false;
        for (Flow& flow : flows_) {
          if (flow.active && !expired(now, flow.expires_at) &&
              same_outbound_flow(flow.packet, packet)) {
            flow.expires_at = now + 300000;
            known = true;
          }
        }
        if (known) {
          return Verdict::accept;
        }
        return opening && remember(packet, now, 300000)
            ? Verdict::accept
            : Verdict::drop;
      }
      if (packet.protocol == Protocol::icmp && packet.icmp_type == 8) {
        return remember(packet, now, 5000) ? Verdict::accept : Verdict::drop;
      }
      return Verdict::drop;
    }

    if (packet.protocol == Protocol::udp && packet.source_port == 67 &&
        packet.destination_port == 68 && dhcp_request_active_ &&
        !expired(now, dhcp_expires_at_)) {
      return Verdict::accept;
    }

    for (Flow& flow : flows_) {
      if (flow.active && expired(now, flow.expires_at)) {
        flow.active = false;
      }
      if (!flow.active || !is_reverse_flow(flow.packet, packet)) {
        continue;
      }
      flow.expires_at = now +
          (packet.protocol == Protocol::icmp ? 5000 :
           packet.protocol == Protocol::tcp ? 300000 : 30000);
      return Verdict::accept;
    }
    return Verdict::drop;
  }
};

} // namespace Firewall

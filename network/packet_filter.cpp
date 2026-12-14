#include "packet_filter.hpp"

namespace Network {
namespace {

constexpr size_t ethernet_header_size = 14;
constexpr uint16_t ether_type_ipv4 = 0x0800;
constexpr uint16_t ether_type_arp = 0x0806;
constexpr uint16_t arp_request = 1;
constexpr uint16_t arp_reply = 2;
constexpr uint8_t ip_protocol_icmp = 1;
constexpr uint8_t ip_protocol_tcp = 6;
constexpr uint8_t ip_protocol_udp = 17;

uint16_t read_be16(const uint8_t* bytes) {
  return static_cast<uint16_t>(
      (static_cast<uint16_t>(bytes[0]) << 8) | bytes[1]);
}

uint32_t read_be32(const uint8_t* bytes) {
  return (static_cast<uint32_t>(bytes[0]) << 24) |
         (static_cast<uint32_t>(bytes[1]) << 16) |
         (static_cast<uint32_t>(bytes[2]) << 8) | bytes[3];
}

uint32_t checksum_sum(const uint8_t* bytes, size_t length, uint32_t sum = 0) {
  size_t offset = 0;
  while (offset + 1 < length) {
    sum += read_be16(bytes + offset);
    offset += 2;
  }
  if (offset < length) {
    sum += static_cast<uint16_t>(bytes[offset] << 8);
  }
  return sum;
}

uint16_t checksum_fold(uint32_t sum) {
  while (sum >> 16) {
    sum = (sum & 0xffffu) + (sum >> 16);
  }
  return static_cast<uint16_t>(~sum);
}

bool checksum_valid(const uint8_t* bytes, size_t length) {
  return checksum_fold(checksum_sum(bytes, length)) == 0;
}

bool transport_checksum_valid(const uint8_t* ip, uint8_t protocol,
                              const uint8_t* payload, size_t length) {
  uint32_t sum = checksum_sum(ip + 12, 8);
  sum += protocol;
  sum += static_cast<uint16_t>(length);
  return checksum_fold(checksum_sum(payload, length, sum)) == 0;
}

bool address_is_zero(const uint8_t* address) {
  return (address[0] | address[1] | address[2] | address[3]) == 0;
}

bool address_is_broadcast(const uint8_t* address) {
  return address[0] == 255 && address[1] == 255 &&
         address[2] == 255 && address[3] == 255;
}

bool mac_is_zero(const uint8_t* address) {
  uint8_t value = 0;
  for (unsigned int i = 0; i < 6; ++i) {
    value |= address[i];
  }
  return value == 0;
}

bool mac_is_broadcast(const uint8_t* address) {
  uint8_t value = 0xff;
  for (unsigned int i = 0; i < 6; ++i) {
    value &= address[i];
  }
  return value == 0xff;
}

bool mac_is_unicast(const uint8_t* address) {
  return !mac_is_zero(address) && (address[0] & 1u) == 0;
}

bool expired(uint32_t now, uint32_t deadline) {
  return static_cast<int32_t>(now - deadline) >= 0;
}

bool same_bytes(const uint8_t* left, const uint8_t* right, size_t length) {
  for (size_t i = 0; i < length; ++i) {
    if (left[i] != right[i]) {
      return false;
    }
  }
  return true;
}

Firewall::Address ipv4_address(const uint8_t* bytes) {
  Firewall::Address address{};
  address.family = Firewall::IpFamily::ipv4;
  for (unsigned int i = 0; i < 4; ++i) {
    address.bytes[i] = bytes[i];
  }
  return address;
}

Firewall::Rule outbound_rule(Firewall::Protocol protocol) {
  Firewall::Rule rule{};
  rule.direction = Firewall::Direction::egress;
  rule.action = Firewall::Action::allow;
  rule.protocol = protocol;
  return rule;
}

void set_port_match(Firewall::Rule& rule, uint16_t source_first,
                    uint16_t source_last, uint16_t destination_first,
                    uint16_t destination_last) {
  rule.match_source_port = true;
  rule.source_port_first = source_first;
  rule.source_port_last = source_last;
  rule.match_destination_port = true;
  rule.destination_port_first = destination_first;
  rule.destination_port_last = destination_last;
}

} // namespace

PacketFilter::PacketFilter() : stateful_(policy_) {
  Firewall::Rule dhcp = outbound_rule(Firewall::Protocol::udp);
  set_port_match(dhcp, 68, 68, 67, 67);
  policy_.add_rule(dhcp);

  Firewall::Rule dns = outbound_rule(Firewall::Protocol::udp);
  dns.match_destination_port = true;
  dns.destination_port_first = 53;
  dns.destination_port_last = 53;
  policy_.add_rule(dns);

  Firewall::Rule icmp = outbound_rule(Firewall::Protocol::icmp);
  policy_.add_rule(icmp);

  Firewall::Rule http = outbound_rule(Firewall::Protocol::tcp);
  http.match_destination_port = true;
  http.destination_port_first = 80;
  http.destination_port_last = 80;
  policy_.add_rule(http);

  Firewall::Rule https = outbound_rule(Firewall::Protocol::tcp);
  https.match_destination_port = true;
  https.destination_port_first = 443;
  https.destination_port_last = 443;
  policy_.add_rule(https);
}

void PacketFilter::set_interface(const uint8_t mac[6],
                                 const uint8_t address[4],
                                 const uint8_t netmask[4],
                                 const uint8_t gateway[4]) {
  const bool changed = !same_bytes(address_, address, sizeof(address_)) ||
      !same_bytes(netmask_, netmask, sizeof(netmask_)) ||
      !same_bytes(gateway_, gateway, sizeof(gateway_));
  if (changed) {
    for (PendingArp& request : pending_arp_) {
      request.active = false;
    }
  }
  for (unsigned int i = 0; i < 6; ++i) {
    mac_[i] = mac[i];
  }
  for (unsigned int i = 0; i < 4; ++i) {
    address_[i] = address[i];
    netmask_[i] = netmask[i];
    gateway_[i] = gateway[i];
  }
}

bool PacketFilter::allow_arp(Firewall::Direction direction,
                             const uint8_t* frame, size_t length,
                             uint32_t now) {
  if ((direction != Firewall::Direction::ingress &&
       direction != Firewall::Direction::egress) ||
      length < ethernet_header_size + 28 ||
      !mac_is_unicast(frame + 6) ||
      read_be16(frame + 14) != 1 ||
      read_be16(frame + 16) != ether_type_ipv4 ||
      frame[18] != 6 || frame[19] != 4) {
    return false;
  }

  const uint16_t operation = read_be16(frame + 20);
  if (operation != arp_request && operation != arp_reply) {
    return false;
  }
  const uint8_t* sender_mac = frame + 22;
  const uint8_t* sender_ip = frame + 28;
  const uint8_t* target_mac = frame + 32;
  const uint8_t* target_ip = frame + 38;
  if (!mac_is_unicast(sender_mac) ||
      !same_bytes(sender_mac, frame + 6, 6) ||
      address_is_broadcast(sender_ip) ||
      (sender_ip[0] >= 224 && sender_ip[0] <= 239)) {
    return false;
  }

  if (direction == Firewall::Direction::ingress) {
    for (PendingArp& request : pending_arp_) {
      if (request.active && expired(now, request.expires_at)) {
        request.active = false;
      }
      if (!request.active || !request.address_conflict_probe) {
        continue;
      }
      if (address_is_zero(sender_ip) &&
          same_bytes(target_ip, request.address, 4)) {
        return operation == arp_request && mac_is_broadcast(frame) &&
               mac_is_zero(target_mac) &&
               !same_bytes(sender_mac, mac_, 6);
      }
      if (same_bytes(sender_ip, request.address, 4)) {
        if (operation == arp_request) {
          return mac_is_broadcast(frame) && mac_is_zero(target_mac);
        }
        return (same_bytes(frame, mac_, 6) || mac_is_broadcast(frame)) &&
               (same_bytes(target_mac, mac_, 6) ||
                mac_is_zero(target_mac));
      }
    }
    if (address_is_zero(sender_ip)) {
      return false;
    }

    const uint32_t local_subnet = read_be32(address_) & read_be32(netmask_);
    const uint32_t sender_subnet = read_be32(sender_ip) & read_be32(netmask_);
    if (address_is_zero(gateway_) ||
        local_subnet != sender_subnet ||
        !same_bytes(target_ip, address_, 4)) {
      return false;
    }
    if (operation == arp_request) {
      return mac_is_broadcast(frame) && mac_is_zero(target_mac);
    }
    if (!same_bytes(frame, mac_, 6) ||
        !same_bytes(target_mac, mac_, 6)) {
      return false;
    }
    for (PendingArp& request : pending_arp_) {
      if (request.active && expired(now, request.expires_at)) {
        request.active = false;
      }
      if (request.active && same_bytes(request.address, sender_ip, 4)) {
        request.active = false;
        return true;
      }
    }
    return false;
  }

  if (!same_bytes(frame + 6, mac_, 6)) {
    return false;
  }
  if (address_is_zero(sender_ip)) {
    if (operation != arp_request || !address_is_zero(address_) ||
        !mac_is_broadcast(frame) || !mac_is_zero(target_mac) ||
        address_is_zero(target_ip) || target_ip[0] == 0 ||
        address_is_broadcast(target_ip) ||
        (target_ip[0] >= 224 && target_ip[0] <= 239)) {
      return false;
    }

    PendingArp* available = nullptr;
    for (PendingArp& request : pending_arp_) {
      if (request.active && expired(now, request.expires_at)) {
        request.active = false;
      }
      if (request.active && request.address_conflict_probe &&
          same_bytes(request.address, target_ip, 4)) {
        available = &request;
        break;
      }
      if (!request.active && !available) {
        available = &request;
      }
    }
    if (!available) {
      return false;
    }
    for (unsigned int i = 0; i < 4; ++i) {
      available->address[i] = target_ip[i];
    }
    available->expires_at = now + 5000;
    available->active = true;
    available->address_conflict_probe = true;
    return true;
  }

  if (!same_bytes(sender_ip, address_, 4)) {
    return false;
  }
  if (operation == arp_reply) {
    return mac_is_unicast(frame) &&
           same_bytes(frame, target_mac, 6) &&
           ((read_be32(target_ip) & read_be32(netmask_)) ==
            (read_be32(address_) & read_be32(netmask_)));
  }
  if (!mac_is_broadcast(frame) || !mac_is_zero(target_mac)) {
    return false;
  }
  const uint32_t source_subnet = read_be32(address_) & read_be32(netmask_);
  const uint32_t target_subnet = read_be32(target_ip) & read_be32(netmask_);
  if (source_subnet != target_subnet &&
      !same_bytes(target_ip, gateway_, 4)) {
    return false;
  }

  PendingArp* available = nullptr;
  for (PendingArp& request : pending_arp_) {
    if (request.active && expired(now, request.expires_at)) {
      request.active = false;
    }
    if (request.active && same_bytes(request.address, target_ip, 4)) {
      available = &request;
      break;
    }
    if (!request.active && !available) {
      available = &request;
    }
  }
  if (!available) {
    return false;
  }
  for (unsigned int i = 0; i < 4; ++i) {
    available->address[i] = target_ip[i];
  }
  available->expires_at = now + 5000;
  available->active = true;
  available->address_conflict_probe = false;
  return true;
}

bool PacketFilter::parse_ipv4(Firewall::Direction direction,
                              const uint8_t* frame, size_t length,
                              Firewall::Packet& packet) const {
  if (length < ethernet_header_size + 20) {
    return false;
  }
  const uint8_t* ip = frame + ethernet_header_size;
  if ((ip[0] >> 4) != 4 || (ip[0] & 0x0f) != 5 || ip[8] == 0) {
    return false;
  }

  const size_t ip_length = read_be16(ip + 2);
  if (ip_length < 20 || ip_length > length - ethernet_header_size ||
      !checksum_valid(ip, 20)) {
    return false;
  }

  const uint16_t fragment = read_be16(ip + 6);
  if ((fragment & 0x8000u) != 0) {
    return false;
  }

  const uint8_t protocol = ip[9];
  const uint8_t* transport = ip + 20;
  const size_t transport_length = ip_length - 20;
  packet.direction = direction;
  packet.source = ipv4_address(ip + 12);
  packet.destination = ipv4_address(ip + 16);
  packet.fragmented = (fragment & 0x3fffu) != 0;

  if (protocol == ip_protocol_tcp) {
    if (transport_length < 20) {
      return false;
    }
    const size_t header_length = static_cast<size_t>(transport[12] >> 4) * 4;
    if (header_length < 20 || header_length > transport_length ||
        !transport_checksum_valid(ip, protocol, transport, transport_length)) {
      return false;
    }
    packet.protocol = Firewall::Protocol::tcp;
    packet.source_port = read_be16(transport);
    packet.destination_port = read_be16(transport + 2);
    packet.has_ports = true;
    packet.tcp_flags = transport[13];
  } else if (protocol == ip_protocol_udp) {
    if (transport_length < 8 ||
        read_be16(transport + 4) != transport_length) {
      return false;
    }
    const uint16_t checksum = read_be16(transport + 6);
    if (checksum != 0 &&
        !transport_checksum_valid(ip, protocol, transport, transport_length)) {
      return false;
    }
    packet.protocol = Firewall::Protocol::udp;
    packet.source_port = read_be16(transport);
    packet.destination_port = read_be16(transport + 2);
    packet.has_ports = true;
  } else if (protocol == ip_protocol_icmp) {
    if (transport_length < 8 || !checksum_valid(transport, transport_length)) {
      return false;
    }
    packet.protocol = Firewall::Protocol::icmp;
    packet.icmp_type = transport[0];
    packet.icmp_identifier = read_be16(transport + 4);
    packet.icmp_sequence = read_be16(transport + 6);
  } else {
    return false;
  }
  packet.headers_valid = true;
  return Firewall::Policy::is_valid(packet);
}

Firewall::Verdict PacketFilter::evaluate(Firewall::Direction direction,
                                         const uint8_t* frame, size_t length,
                                         uint32_t now) {
  if ((direction != Firewall::Direction::ingress &&
       direction != Firewall::Direction::egress) ||
      !frame || length < ethernet_header_size || length > 1536 ||
      !mac_is_unicast(frame + 6)) {
    return Firewall::Verdict::drop;
  }

  if (direction == Firewall::Direction::egress &&
      !same_bytes(frame + 6, mac_, 6)) {
    return Firewall::Verdict::drop;
  }
  if (direction == Firewall::Direction::ingress &&
      !same_bytes(frame, mac_, 6) && !mac_is_broadcast(frame)) {
    return Firewall::Verdict::drop;
  }

  const uint16_t ether_type = read_be16(frame + 12);
  if (ether_type == ether_type_arp) {
    return allow_arp(direction, frame, length, now)
        ? Firewall::Verdict::accept
        : Firewall::Verdict::drop;
  }
  if (ether_type != ether_type_ipv4) {
    return Firewall::Verdict::drop;
  }

  Firewall::Packet packet{};
  if (!parse_ipv4(direction, frame, length, packet)) {
    return Firewall::Verdict::drop;
  }
  return stateful_.evaluate(packet, now);
}

} // namespace Network

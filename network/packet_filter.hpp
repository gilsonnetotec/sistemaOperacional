#pragma once

#include <stddef.h>
#include <stdint.h>

#include "../firewall.hpp"

namespace Network {

class PacketFilter {
  struct PendingArp {
    uint8_t address[4]{};
    uint32_t expires_at = 0;
    bool active = false;
    bool address_conflict_probe = false;
  };

  Firewall::Policy policy_;
  Firewall::StatefulPolicy stateful_;
  uint8_t mac_[6]{};
  uint8_t address_[4]{};
  uint8_t netmask_[4]{};
  uint8_t gateway_[4]{};
  PendingArp pending_arp_[4]{};

  bool allow_arp(Firewall::Direction direction, const uint8_t* frame,
                 size_t length, uint32_t now);
  bool parse_ipv4(Firewall::Direction direction, const uint8_t* frame,
                  size_t length, Firewall::Packet& packet) const;

public:
  PacketFilter();

  void set_interface(const uint8_t mac[6], const uint8_t address[4],
                     const uint8_t netmask[4], const uint8_t gateway[4]);
  Firewall::Verdict evaluate(Firewall::Direction direction,
                             const uint8_t* frame, size_t length,
                             uint32_t now);
};

}

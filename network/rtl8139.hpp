#pragma once

#include <stddef.h>
#include <stdint.h>

namespace Network {

using FrameReceiver = void (*)(const uint8_t* frame, size_t length);

bool rtl8139_initialize(FrameReceiver receiver, uint8_t mac[6]);
void rtl8139_poll();
bool rtl8139_transmit(const uint8_t* frame, size_t length);
bool rtl8139_available();

}

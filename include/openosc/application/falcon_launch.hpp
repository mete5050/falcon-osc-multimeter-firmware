#pragma once
#include <cstdint>

namespace openosc::falcon {
// Falcon fork: the power-off launch animation (about 1.7 s, LVGL not involved), drawn just before
// PowerControl::powerOff(). Only for a user power-off: not for the low battery cut-off, a restart,
// Recovery or a failed shutdown.
struct Colors { uint32_t background, foreground, accent, muted; };
void launch(const Colors &colors, unsigned brightnessPercent);
} // namespace openosc::falcon

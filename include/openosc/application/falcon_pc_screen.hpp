#pragma once
#include <cstdint>

// Falcon fork §11.2: the PC mode card, drawn without LVGL straight into the framebuffer the LTDC shows
// (as the power-off launch does). The caller has LVGL stopped: no refresh runs while the card is up,
// and the whole screen is invalidated when it goes. Text is a built-in 5x7 ASCII font, scaled.
namespace openosc::falcon::pc_screen {
struct Colors { uint32_t background, foreground, accent, muted; };
// The whole card: logo, title, `reading`, the host's `text`, the exit hint.
void full(const Colors &colors, const char *reading, const char *text);
// Falcon standby (display dimmed after 10 min idle): the same card, titled STANDBY, the time below.
void standby(const Colors &colors, const char *reading, const char *time);
// The reading and host lines only (their band cleared first).
void lines(const Colors &colors, const char *reading, const char *text);
} // namespace openosc::falcon::pc_screen

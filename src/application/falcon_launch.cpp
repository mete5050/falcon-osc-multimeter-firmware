// Falcon fork: the power-off launch. ZENIT lifts off the bottom of a black screen on a flickering flame,
// then "FALCON / SEE YOU ON THE PAD" and the backlight fades. Drawn without LVGL, straight into the
// panel's two framebuffers (0x24000000, linker-checked) and flipped on vertical blanking, as
// boot_splash::draw does for the boot screen. Every frame services the watchdog.
#include "openosc/application/falcon_launch.hpp"
#include "openosc/display/display.hpp"
#include "openosc/platform/board.hpp"
#include "openosc/platform/power.hpp"
#include "openosc/platform/watchdog.hpp"
#include "stm32h7xx_hal.h"
#include "../ui/components/zenit_mask.inc"
#include <cstring>

namespace openosc::falcon {
namespace {
namespace z = ui::zenit_mask;
constexpr unsigned W = Display::Width, H = Display::Height, Pixels = W * H;
uint16_t *const Buffers[2] = {reinterpret_cast<uint16_t *>(Display::FrameAddress),
                              reinterpret_cast<uint16_t *>(Display::FrameAddress) + Pixels};

constexpr uint16_t rgb565(uint32_t c) {
    return uint16_t((c >> 8 & 0xf800) | (c >> 5 & 0x07e0) | (c >> 3 & 0x001f));
}
uint16_t blend(uint16_t under, uint16_t over, unsigned alpha) { // alpha 0..255
    if (alpha >= 250) return over;
    if (alpha < 6) return under;
    const unsigned a = alpha, b = 255 - alpha;
    const unsigned r = ((over >> 11) * a + (under >> 11) * b) / 255;
    const unsigned g = ((over >> 5 & 63) * a + (under >> 5 & 63) * b) / 255;
    const unsigned bl = ((over & 31) * a + (under & 31) * b) / 255;
    return uint16_t(r << 11 | g << 5 | bl);
}
void mask(uint16_t *frame, const uint8_t *alpha, int mw, int mh, int x0, int y0, uint16_t color) {
    for (int y = 0; y < mh; ++y) {
        const int py = y0 + y;
        if (py < 0 || py >= int(H)) continue;
        for (int x = 0; x < mw; ++x) {
            const int px = x0 + x;
            if (px < 0 || px >= int(W)) continue;
            if (const uint8_t a = alpha[y * mw + x]) frame[py * W + px] = blend(frame[py * W + px], color, a);
        }
    }
}
// A flame below the tail: a few stacked triangles, each narrower and hotter, jittered per frame.
void flame(uint16_t *frame, int cx, int top, int length, uint32_t seed) {
    static constexpr uint32_t colors[] = {0xE3202A, 0xFF7A1A, 0xFFD23F, 0xFFF4C2};
    for (unsigned layer = 0; layer < 4; ++layer) {
        seed = seed * 1664525u + 1013904223u;
        const int len = length * int(4 - layer) / 4 + int(seed >> 28) - 7;
        const int half = 7 - int(layer) * 2;
        const uint16_t color = rgb565(colors[layer]);
        for (int dy = 0; dy < len; ++dy) {
            const int y = top + dy;
            if (y < 0 || y >= int(H)) continue;
            const int w = half * (len - dy) / (len > 0 ? len : 1);
            for (int x = cx - w; x <= cx + w; ++x)
                if (x >= 0 && x < int(W)) frame[y * W + x] = color;
        }
    }
}
uint16_t *backBuffer() {
    return LTDC_Layer1->CFBAR == uint32_t(reinterpret_cast<uintptr_t>(Buffers[0])) ? Buffers[1] : Buffers[0];
}
void flip(uint16_t *frame) {
    SCB_CleanDCache_by_Addr(reinterpret_cast<uint32_t *>(frame), int(Pixels * 2));
    LTDC_Layer1->CFBAR = uint32_t(reinterpret_cast<uintptr_t>(frame));
    LTDC->SRCR = LTDC_SRCR_VBR; // Takes effect on the next vertical blanking.
    const uint32_t started = Board::milliseconds();
    while ((LTDC->SRCR & LTDC_SRCR_VBR) && Board::milliseconds() - started < 40) {}
}
void wait(uint32_t until) {
    while (int32_t(Board::milliseconds() - until) < 0) { Watchdog::progress(); }
}
} // namespace

void launch(const Colors &colors, unsigned brightness) {
    const uint16_t black = rgb565(colors.background), body = rgb565(colors.foreground),
                   trim = rgb565(colors.accent), muted = rgb565(colors.muted);
    PowerControl::backlight(true);
    PowerControl::brightness(brightness < 10 ? 10 : brightness);
    const int x0 = int(W - z::UpWidth) / 2;
    const uint32_t start = Board::milliseconds();
    // 0-900 ms: lift-off. Position from the bottom with constant acceleration until it leaves the screen.
    for (uint32_t frameIndex = 0;; ++frameIndex) {
        const uint32_t t = Board::milliseconds() - start;
        if (t > 900) break;
        const int travel = int(H) + z::UpHeight + 60; // Off the top, flame included.
        const int y = int(H) - 10 - int(uint64_t(travel) * t * t / (900u * 900u));
        auto *frame = backBuffer();
        for (unsigned i = 0; i < Pixels; ++i) frame[i] = black;
        const int top = y - z::UpHeight + (t < 120 ? int(z::UpHeight) - int(z::UpHeight * t / 120) : 0);
        mask(frame, z::UpBody, z::UpWidth, z::UpHeight, x0, top, body);
        mask(frame, z::UpTrim, z::UpWidth, z::UpHeight, x0, top, trim);
        flame(frame, int(W / 2), top + z::UpHeight - 2, 16 + int(t / 25), frameIndex * 2654435761u + t);
        flip(frame);
        Watchdog::progress();
    }
    // 900-1300 ms: the team's sign-off.
    auto *frame = backBuffer();
    for (unsigned i = 0; i < Pixels; ++i) frame[i] = black;
    mask(frame, z::Title, z::TitleWidth, z::TitleHeight, int(W - z::TitleWidth) / 2, 92, trim);
    mask(frame, z::Pad, z::PadWidth, z::PadHeight, int(W - z::PadWidth) / 2, 128, muted);
    flip(frame);
    wait(start + 1300);
    // 1300-1700 ms: the backlight fades out.
    const unsigned from = brightness < 10 ? 10 : brightness;
    for (unsigned step = 1; step <= 10; ++step) {
        PowerControl::brightness(from * (10 - step) / 10);
        wait(start + 1300 + step * 40);
    }
    PowerControl::backlight(false);
}
} // namespace openosc::falcon

#include "openosc/platform/rtc_clock.hpp"
#if defined(OPENOSC_APPLICATION)
#include "openosc/platform/board.hpp"
#include "stm32h7xx_hal.h"
#include <cstdio>

namespace openosc {
namespace {
constexpr uint32_t Magic = 0x46414c43; // Backup register 0: the calendar was set by this firmware.
constexpr uint32_t SelectLse = RCC_BDCR_RTCSEL_0;
bool running() {
    constexpr uint32_t bits = RCC_BDCR_LSERDY | RCC_BDCR_RTCEN;
    return (RCC->BDCR & bits) == bits && (RCC->BDCR & RCC_BDCR_RTCSEL) == SelectLse;
}
constexpr uint32_t bcd(unsigned v) { return v / 10 << 4 | v % 10; }
constexpr unsigned binary(uint32_t v) { return (v >> 4) * 10 + (v & 15); }
} // namespace

void RtcClock::begin() {
    __HAL_RCC_RTC_CLK_ENABLE();
    PWR->CR1 |= PWR_CR1_DBP; // The backup domain writable.
    const uint32_t start = Board::milliseconds();
    while (!(PWR->CR1 & PWR_CR1_DBP)) if (uint32_t(Board::milliseconds() - start) > 2) return;
    if (!(RCC->BDCR & RCC_BDCR_LSEON)) {
        RCC->BDCR = (RCC->BDCR & ~RCC_BDCR_LSEDRV) | RCC_BDCR_LSEDRV_0; // Medium low drive.
        RCC->BDCR |= RCC_BDCR_LSEON;
    }
}
uint32_t RtcClock::read() {
    if (!running() || TAMP->BKP0R != Magic || !(RTC->ICSR & RTC_ICSR_INITS)) return 0;
    uint32_t time, date;
    unsigned tries = 4; // BYPSHAD: the counters themselves, read until two passes agree.
    do { time = RTC->TR; date = RTC->DR; } while ((time != RTC->TR || date != RTC->DR) && --tries);
    if (!tries) return 0;
    CivilTime t;
    t.year = binary(date >> 16 & 0xff); t.month = binary(date >> 8 & 0x1f); t.day = binary(date & 0x3f);
    t.hour = binary(time >> 16 & 0x3f); t.minute = binary(time >> 8 & 0x7f); t.second = binary(time & 0x7f);
    return t.month >= 1 && t.month <= 12 && t.day >= 1 ? t.utc() : 0;
}
bool RtcClock::write(uint32_t utc) {
    if (utc < CivilTime::First || utc > CivilTime::Last || !(RCC->BDCR & RCC_BDCR_LSERDY)) return false;
    const uint32_t selected = RCC->BDCR & RCC_BDCR_RTCSEL;
    if (selected && selected != SelectLse) return false; // Only a backup domain reset could change it.
    RCC->BDCR |= SelectLse | RCC_BDCR_RTCEN;
    const auto t = CivilTime::from(utc);
    RTC->WPR = 0xCA; RTC->WPR = 0x53;
    RTC->ICSR |= RTC_ICSR_INIT;
    const uint32_t start = Board::milliseconds();
    bool ready = true;
    while (ready && !(RTC->ICSR & RTC_ICSR_INITF)) ready = uint32_t(Board::milliseconds() - start) <= 3;
    if (ready) {
        RTC->CR = (RTC->CR & ~RTC_CR_FMT) | RTC_CR_BYPSHAD;
        RTC->PRER = 255; RTC->PRER = 127u << 16 | 255; // 32768 Hz to 1 Hz, in two writes.
        RTC->TR = bcd(t.hour) << 16 | bcd(t.minute) << 8 | bcd(t.second);
        RTC->DR = bcd(t.year) << 16 | uint32_t(t.weekday) << 13 | bcd(t.month) << 8 | bcd(t.day);
        TAMP->BKP0R = Magic;
    }
    RTC->ICSR &= ~RTC_ICSR_INIT;
    RTC->WPR = 0xFF;
    return ready;
}
void RtcClock::describe(char *text, size_t size) {
    const uint32_t b = RCC->BDCR;
    std::snprintf(text, size, "lse,%d,%d,sel,%u,kept,%d", b & RCC_BDCR_LSEON ? 1 : 0, b & RCC_BDCR_LSERDY ? 1 : 0,
                  unsigned((b & RCC_BDCR_RTCSEL) >> RCC_BDCR_RTCSEL_Pos), read() ? 1 : 0);
}
} // namespace openosc
#endif

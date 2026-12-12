// Falcon clock (include/openosc/platform/rtc_clock.hpp): UTC seconds to the RTC's calendar and back.
#include "openosc/platform/rtc_clock.hpp"
#include <unity.h>
using openosc::CivilTime;
namespace {
void test_known_dates() {
    const auto t = CivilTime::from(1709210096); // 2024-02-29 12:34:56, a Thursday.
    TEST_ASSERT_EQUAL_UINT(24, t.year); TEST_ASSERT_EQUAL_UINT(2, t.month); TEST_ASSERT_EQUAL_UINT(29, t.day);
    TEST_ASSERT_EQUAL_UINT(12, t.hour); TEST_ASSERT_EQUAL_UINT(34, t.minute); TEST_ASSERT_EQUAL_UINT(56, t.second);
    TEST_ASSERT_EQUAL_UINT(4, t.weekday);
    const auto first = CivilTime::from(CivilTime::First), last = CivilTime::from(CivilTime::Last);
    TEST_ASSERT_EQUAL_UINT(0, first.year); TEST_ASSERT_EQUAL_UINT(1, first.month); TEST_ASSERT_EQUAL_UINT(1, first.day);
    TEST_ASSERT_EQUAL_UINT(99, last.year); TEST_ASSERT_EQUAL_UINT(12, last.month); TEST_ASSERT_EQUAL_UINT(31, last.day);
}
void test_round_trip() {
    for (uint64_t utc = CivilTime::First; utc <= CivilTime::Last; utc += 86400 * 3 + 12345)
        TEST_ASSERT_EQUAL_UINT32(uint32_t(utc), CivilTime::from(uint32_t(utc)).utc());
    TEST_ASSERT_EQUAL_UINT32(CivilTime::Last, CivilTime::from(CivilTime::Last).utc());
}
} // namespace
void setUp() {}
void tearDown() {}
int main() {
    UNITY_BEGIN();
    RUN_TEST(test_known_dates);
    RUN_TEST(test_round_trip);
    return UNITY_END();
}

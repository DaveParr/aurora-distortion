#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "doctest.h"
#include "../leds.h"

using namespace heat;

TEST_CASE("ring is green when clean")
{
    Rgb c = ringColour(0.f);
    CHECK(c.g == doctest::Approx(1.f));
    CHECK(c.r == doctest::Approx(0.f));
    CHECK(c.b == doctest::Approx(0.f));
}

TEST_CASE("ring is purple (blue + red, no green) when heavily clipped")
{
    Rgb c = ringColour(1.f);
    CHECK(c.g == doctest::Approx(0.f));
    CHECK(c.b == doctest::Approx(1.f));
    CHECK(c.r > 0.4f);
}

TEST_CASE("ring passes through blue in the middle")
{
    Rgb c = ringColour(1.f / 6.f);
    CHECK(c.b == doctest::Approx(1.f));
    CHECK(c.g == doctest::Approx(0.f));
    CHECK(c.r == doctest::Approx(0.f));
}

TEST_CASE("meter fills LEDs in order")
{
    CHECK(meterBrightness(0, 0.f) == doctest::Approx(0.f));
    CHECK(meterBrightness(0, 1.f / 6.f) == doctest::Approx(1.f));
    CHECK(meterBrightness(5, 0.5f) == doctest::Approx(0.f));
    CHECK(meterBrightness(2, 0.5f) == doctest::Approx(1.f));
    CHECK(meterBrightness(5, 1.f) == doctest::Approx(1.f));
}

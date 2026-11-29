#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "doctest.h"
#include "../controls.h"

using namespace heat;

TEST_CASE("knobPlusCv sums and clamps")
{
    CHECK(knobPlusCv(0.3f, 0.2f) == doctest::Approx(0.5f));
    CHECK(knobPlusCv(0.9f, 0.5f) == doctest::Approx(1.f));
    CHECK(knobPlusCv(0.1f, -0.5f) == doctest::Approx(0.f));
}

TEST_CASE("ShiftParam ignores the knob when shift is not held")
{
    ShiftParam p(0.4f);
    p.update(false, 0.9f);
    CHECK(p.value() == doctest::Approx(0.4f));
}

TEST_CASE("ShiftParam does not jump when shift is pressed, only after the knob moves")
{
    ShiftParam p(0.4f);
    p.update(true, 0.8f);               // shift down, knob far from value
    CHECK(p.value() == doctest::Approx(0.4f));
    p.update(true, 0.81f);              // tiny wiggle
    CHECK(p.value() == doctest::Approx(0.4f));
    p.update(true, 0.5f);               // real move
    CHECK(p.value() == doctest::Approx(0.5f));
    p.update(false, 0.1f);              // release: value kept
    CHECK(p.value() == doctest::Approx(0.5f));
}

TEST_CASE("Toggle flips on rising edges only")
{
    Toggle t;
    t.update(false); CHECK_FALSE(t.state());
    t.update(true);  CHECK(t.state());
    t.update(true);  CHECK(t.state());     // held
    t.update(false); CHECK(t.state());
    t.update(true);  CHECK_FALSE(t.state());
}

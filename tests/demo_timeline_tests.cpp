#include "DemoTimeline.hpp"
#include <cmath>
#include <cstdlib>
#include <iostream>
using fieldlite::DemoTimeline;
bool Near(float a, float b) { return std::fabs(a-b) < 0.001f; }
int main() {
    int failures = 0;
    auto check = [&](bool ok, const char* text) {
        if (!ok) { std::cerr << "FAIL: " << text << '\n'; ++failures; }
    };
    DemoTimeline normal(false);
    check(normal.CombatReady() && Near(normal.Advance(0.1f), 0.1f), "ordinary matches begin immediately");
    DemoTimeline demo(true);
    check(!demo.CombatReady() && Near(demo.PracticeRemaining(), 8.0f), "demo starts with eight seconds of practice");
    check(Near(demo.Advance(3.0f), 0.0f) && Near(demo.PracticeRemaining(), 5.0f), "match timer does not run during practice");
    check(Near(demo.Advance(6.0f), 1.0f) && demo.CombatReady(), "first combat frame receives only time after practice");
    check(Near(demo.Advance(0.1f), 0.1f) && Near(demo.PracticeRemaining(), 0.0f), "timed battle continues normally");
    DemoTimeline rematch(true);
    check(!rematch.CombatReady() && Near(rematch.PracticeRemaining(), 8.0f), "rematch starts a new practice period");
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}

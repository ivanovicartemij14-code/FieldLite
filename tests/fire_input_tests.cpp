#include "FireInputGate.hpp"
#include <iostream>

int main() {
    fieldlite::FireInputGate gate;
    int failures = 0;
    auto check = [&](bool ok, const char* text) {
        if (!ok) { std::cerr << "FAIL: " << text << '\n'; ++failures; }
    };
    gate.BeginPlay();
    check(!gate.Sample(true), "clicking deploy cannot fire");
    check(!gate.Sample(true), "holding the menu click across frames cannot fire");
    check(!gate.Sample(false), "release does not fire");
    check(gate.Sample(true) && gate.Sample(true), "intentional click and automatic hold work");
    gate.BeginPlay();
    check(!gate.Sample(true), "clicking resume or rematch does not reuse the previous gate state");
    check(!gate.Sample(false) && gate.Sample(true), "intentional fire works after entry and release");
    gate.BeginPlay();
    check(!gate.Sample(false) && gate.Sample(true), "keyboard entry does not swallow the next click");
    return failures != 0;
}

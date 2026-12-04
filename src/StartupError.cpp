#include "StartupError.hpp"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

void ShowStartupError(const char* message) {
    MessageBoxA(nullptr, message, "FieldLite startup error", MB_OK | MB_ICONERROR);
}
#else
void ShowStartupError(const char*) {}
#endif

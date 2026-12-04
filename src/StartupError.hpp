#pragma once

// Windows-specific dialog lives in a separate translation unit so the Win32
// headers cannot collide with raylib's DrawText, Rectangle or CloseWindow API.
void ShowStartupError(const char* message);

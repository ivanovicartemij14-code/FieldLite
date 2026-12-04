@echo off
setlocal
cd /d "%~dp0" || exit /b 1
rem Requires CMake 3.24+ and Visual Studio 2022 with C++ tools.
cmake -S . -B build -A x64 -D BUILD_TESTING=ON -D FIELDLITE_HIDE_CONSOLE=ON || exit /b 1
cmake --build build --config Release --parallel || exit /b 1
ctest --test-dir build -C Release --output-on-failure || exit /b 1
cmake --install build --config Release --component FieldLiteRuntime --prefix "%CD%\dist" || exit /b 1
cmake -DROOT="%CD%\dist" -P tests/check_nature_assets.cmake || exit /b 1
echo Game and assets: "%CD%\dist"
endlocal

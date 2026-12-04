cmake_minimum_required(VERSION 3.24)
project(FieldLite VERSION 2.0.0 LANGUAGES C CXX)

if(MSVC)
    # All targets, including raylib's dependencies, use /MT or /MTd.
    # Windows release won't require a separate VC++ redistributable.
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

set(CMAKE_C_STANDARD 99)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(FetchContent)
set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(BUILD_GAMES OFF CACHE BOOL "" FORCE)
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
FetchContent_Declare(raylib
    URL https://github.com/raysan5/raylib/archive/refs/tags/6.2.tar.gz
    URL_HASH SHA256=df7a13129b1bec9e73a6962efff170beba310ee6eab8f94cd000b7316b4db5ee
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)
FetchContent_MakeAvailable(raylib)

add_library(fieldlite_core STATIC
    src/Simulation.cpp
    src/GameSession.cpp
    src/TrainingRange.cpp
    src/Maps.cpp
    src/Match.cpp
    src/Vehicles.cpp
    src/Weapons.cpp
)
target_include_directories(fieldlite_core PUBLIC src)
target_compile_features(fieldlite_core PUBLIC cxx_std_17)

add_executable(FieldLite src/main.cpp src/StartupError.cpp)
target_link_libraries(FieldLite PRIVATE fieldlite_core raylib)
if(WIN32)
    target_link_libraries(FieldLite PRIVATE user32)
endif()
if(MSVC)
    target_compile_options(FieldLite PRIVATE /W4)
    target_compile_options(fieldlite_core PRIVATE /W4)
else()
    target_compile_options(FieldLite PRIVATE -Wall -Wextra -Wpedantic)
    target_compile_options(fieldlite_core PRIVATE -Wall -Wextra -Wpedantic)
endif()
if(MINGW)
    # Keep the Windows download self-contained: no MinGW runtime DLLs.
    target_link_options(FieldLite PRIVATE -static -static-libgcc -static-libstdc++)
endif()

# A normal console application also prints raylib diagnostics during development.
# Use -D FIELDLITE_HIDE_CONSOLE=ON for a release without a console window.
option(FIELDLITE_HIDE_CONSOLE "Hide console window on Windows" OFF)
if(WIN32 AND FIELDLITE_HIDE_CONSOLE)
    set_target_properties(FieldLite PROPERTIES WIN32_EXECUTABLE TRUE)
endif()

# The GitHub branch carries complete licensed resources as one unpackable file.
set(FIELDLITE_ASSET_DIR "${CMAKE_CURRENT_SOURCE_DIR}/assets")
if(NOT IS_DIRECTORY "${FIELDLITE_ASSET_DIR}")
    if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/FieldLite-resources.zip")
        message(FATAL_ERROR "Neither assets/ nor FieldLite-resources.zip was found.")
    endif()
    set(resource_root "${CMAKE_CURRENT_BINARY_DIR}/fieldlite-resources")
    file(MAKE_DIRECTORY "${resource_root}")
    file(ARCHIVE_EXTRACT INPUT "${CMAKE_CURRENT_SOURCE_DIR}/FieldLite-resources.zip" DESTINATION "${resource_root}")
    set(FIELDLITE_ASSET_DIR "${resource_root}/assets")
endif()

include(CTest)
if(BUILD_TESTING)
    add_test(NAME environment_assets
        COMMAND "${CMAKE_COMMAND}" "-DROOT=$<TARGET_FILE_DIR:FieldLite>"
                -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_nature_assets.cmake")
    add_executable(environment_model_tests tests/environment_model_tests.c)
    target_include_directories(environment_model_tests PRIVATE "${raylib_SOURCE_DIR}/src/external")
    file(GLOB environment_models CONFIGURE_DEPENDS "${FIELDLITE_ASSET_DIR}/nature/*.glb" "${FIELDLITE_ASSET_DIR}/iron/*.glb"
         "${FIELDLITE_ASSET_DIR}/troops/*.glb" "${FIELDLITE_ASSET_DIR}/scenery/*.glb" "${FIELDLITE_ASSET_DIR}/viewmodels/*.glb" "${FIELDLITE_ASSET_DIR}/vehicles/*.glb")
    add_test(NAME environment_models COMMAND environment_model_tests ${environment_models})
    add_executable(simulation_tests tests/simulation_tests.cpp)
    target_link_libraries(simulation_tests PRIVATE fieldlite_core)
    add_test(NAME simulation_tests COMMAND simulation_tests)
    foreach(component IN ITEMS maps match vehicles weapons demo_timeline scene_detail fire_input player_movement viewmodel_motion ui_progress training_range game_session)
        add_executable(${component}_tests tests/${component}_tests.cpp)
        target_link_libraries(${component}_tests PRIVATE fieldlite_core)
        add_test(NAME ${component}_tests COMMAND ${component}_tests)
    endforeach()
    foreach(component IN ITEMS weather spatial_audio)
        add_executable(${component}_tests tests/${component}_tests.cpp)
        target_include_directories(${component}_tests PRIVATE src)
        target_link_libraries(${component}_tests PRIVATE raylib)
        add_test(NAME ${component}_tests COMMAND ${component}_tests)
    endforeach()
    add_executable(battle_stress_tests tests/battle_stress_tests.cpp)
    target_link_libraries(battle_stress_tests PRIVATE fieldlite_core)
    add_test(NAME battle_stress_tests COMMAND battle_stress_tests)
endif()

install(TARGETS FieldLite RUNTIME DESTINATION . COMPONENT FieldLiteRuntime)
install(FILES raylib_LICENSE.txt DESTINATION . COMPONENT FieldLiteRuntime)

set(FIELDLITE_UI_DIR "${CMAKE_CURRENT_SOURCE_DIR}/ui-fonts")
if(NOT IS_DIRECTORY "${FIELDLITE_UI_DIR}")
    if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/FieldLite-ui-fonts.zip")
        message(FATAL_ERROR "The Meridian font assets are missing.")
    endif()
    set(ui_root "${CMAKE_CURRENT_BINARY_DIR}/fieldlite-fonts")
    file(MAKE_DIRECTORY "${ui_root}")
    file(ARCHIVE_EXTRACT INPUT "${CMAKE_CURRENT_SOURCE_DIR}/FieldLite-ui-fonts.zip" DESTINATION "${ui_root}")
    set(FIELDLITE_UI_DIR "${ui_root}/ui-fonts")
endif()

# Copy optional external asset packs beside the executable.
add_custom_target(fieldlite_assets
    COMMAND "${CMAKE_COMMAND}" -E copy_directory
            "${FIELDLITE_ASSET_DIR}" "$<TARGET_FILE_DIR:FieldLite>/assets"
    COMMAND "${CMAKE_COMMAND}" -E copy_directory
            "${FIELDLITE_UI_DIR}" "$<TARGET_FILE_DIR:FieldLite>/assets/ui"
    VERBATIM)
add_dependencies(FieldLite fieldlite_assets)
install(DIRECTORY "${FIELDLITE_ASSET_DIR}/" DESTINATION assets COMPONENT FieldLiteRuntime)

install(DIRECTORY "${FIELDLITE_UI_DIR}/" DESTINATION assets/ui COMPONENT FieldLiteRuntime)

cmake_minimum_required(VERSION 3.22)
project(LXMusicNative VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
option(LX_ENABLE_TESTS "Build tests" ON)

add_library(lx_core
  native-desktop/src/core/player_state.cpp
  native-desktop/src/storage/settings.cpp
  native-desktop/src/audio/audio_engine.cpp
  native-desktop/src/audio/wasapi_output.cpp
  native-desktop/src/audio/wav_decoder.cpp
  native-desktop/src/audio/wav_player.cpp
  native-desktop/src/audio/media_decoder.cpp
  native-desktop/src/platform/windows/windows_shell.cpp
  native-desktop/src/storage/sqlite_compat.cpp
  native-desktop/src/storage/database_locator.cpp
  native-desktop/src/storage/database_migration.cpp
)
target_include_directories(lx_core PUBLIC native-desktop/src)
target_compile_definitions(lx_core PUBLIC UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN)
if(UNIX AND NOT APPLE)
  target_link_libraries(lx_core PRIVATE dl)
endif()
if(MSVC)
  target_compile_options(lx_core PRIVATE /W4 /permissive-)
else()
  target_compile_options(lx_core PRIVATE -Wall -Wextra -Wpedantic -Wno-misleading-indentation -Wno-cast-function-type)
endif()

if(WIN32)
  add_executable(lx-music WIN32
    native-desktop/src/app/main.cpp
    native-desktop/src/platform/windows/win32_app.cpp
  )
  target_link_libraries(lx-music PRIVATE lx_core user32 gdi32 shell32 ole32 shlwapi comctl32)
  target_compile_definitions(lx-music PRIVATE LX_PLATFORM_WINDOWS=1)
else()
  add_executable(lx-music native-desktop/src/app/main.cpp)
  target_compile_definitions(lx-music PRIVATE LX_PLATFORM_HEADLESS=1)
endif()
target_link_libraries(lx-music PRIVATE lx_core)
if(WIN32)
  target_link_libraries(lx-music PRIVATE mfplat mfreadwrite mfuuid winhttp)
endif()
if(MINGW)
  target_link_options(lx-music PRIVATE -static-libgcc -static-libstdc++)
  set_target_properties(lx-music PROPERTIES OUTPUT_NAME "lx-music-native-win64")
endif()

if(LX_ENABLE_TESTS)
  enable_testing()
  add_executable(lx-core-tests
    native-desktop/tests/core_tests.cpp
  )
  target_link_libraries(lx-core-tests PRIVATE lx_core)
  add_test(NAME lx-core-tests COMMAND lx-core-tests)
endif()

include(GNUInstallDirs)
install(TARGETS lx-music RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})














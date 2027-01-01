cmake_minimum_required(VERSION 3.22)
project(LXMusicNative VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
option(LX_ENABLE_TESTS "Build tests" ON)
if(MSVC)
  add_compile_options($<$<COMPILE_LANGUAGE:CXX>:/utf-8>)
endif()

add_library(lx_core
  native-desktop/src/core/player_state.cpp
  native-desktop/src/core/playlist.cpp
  native-desktop/src/storage/settings.cpp
  native-desktop/src/audio/audio_engine.cpp
  native-desktop/src/audio/wasapi_output.cpp
  native-desktop/src/audio/wav_decoder.cpp
  native-desktop/src/audio/wav_player.cpp
  native-desktop/src/audio/media_decoder.cpp
  native-desktop/src/platform/windows/windows_shell.cpp
  native-desktop/src/storage/sqlite_compat.cpp
  native-desktop/src/storage/playlist_store.cpp
  native-desktop/src/storage/playlist_export.cpp
  native-desktop/src/storage/database_locator.cpp
  native-desktop/src/storage/database_migration.cpp
)
target_include_directories(lx_core PUBLIC native-desktop/src)
target_compile_definitions(lx_core PUBLIC UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN)
if(MINGW AND NOT DEFINED ZLIB_ROOT)
  get_filename_component(_mingw_bin "${CMAKE_CXX_COMPILER}" DIRECTORY)
  get_filename_component(ZLIB_ROOT "${_mingw_bin}" DIRECTORY)
endif()
find_package(ZLIB QUIET)
if(ZLIB_FOUND)
  target_link_libraries(lx_core PUBLIC ZLIB::ZLIB)
  target_compile_definitions(lx_core PUBLIC LX_WITH_ZLIB)
else()
  message(WARNING "zlib not found. Compressed LXMC import will be disabled.")
endif()
if(UNIX AND NOT APPLE)
  target_link_libraries(lx_core PRIVATE dl)
endif()
if(MSVC)
  target_compile_options(lx_core PRIVATE /W4 /permissive-)
else()
  target_compile_options(lx_core PRIVATE -Wall -Wextra -Wpedantic -Wno-misleading-indentation -Wno-cast-function-type)
endif()

if(WIN32)
  enable_language(C)
  if(POLICY CMP0135)
    cmake_policy(SET CMP0135 NEW)
  endif()
  include(FetchContent)
  FetchContent_Declare(lx_drflac
    URL https://codeload.github.com/mackron/dr_libs/tar.gz/refs/tags/flac-0.13.4
    URL_HASH SHA256=bb1ba8d206d8bf2c2fb20d93f4ca4c592d4cbf4621fd7a7711529699c3298d14
    SOURCE_SUBDIR headers-only)
  FetchContent_MakeAvailable(lx_drflac)
  target_include_directories(lx_core SYSTEM PRIVATE "${lx_drflac_SOURCE_DIR}")
  configure_file("${lx_drflac_SOURCE_DIR}/LICENSE" dr_flac-LICENSE.txt COPYONLY)
  FetchContent_Declare(lx_utfcpp
    URL https://codeload.github.com/nemtrif/utfcpp/tar.gz/refs/tags/v4.0.6
    URL_HASH SHA256=6920a6a5d6a04b9a89b2a89af7132f8acefd46e0c2a7b190350539e9213816c0
    SOURCE_SUBDIR headers-only)
  FetchContent_MakeAvailable(lx_utfcpp)
  set(utf8cpp_INCLUDE_DIR "${lx_utfcpp_SOURCE_DIR}/source")
  set(BUILD_BINDINGS OFF CACHE BOOL "Build TagLib C bindings")
  set(BUILD_TESTING OFF CACHE BOOL "Build dependency tests")
  FetchContent_Declare(lx_taglib
    URL https://codeload.github.com/taglib/taglib/tar.gz/refs/tags/v2.1.1
    URL_HASH SHA256=bd57924496a272322d6f9252502da4e620b6ab9777992e8934779ebd64babd6e)
  FetchContent_MakeAvailable(lx_taglib)
  target_include_directories(lx_core SYSTEM PRIVATE "${lx_taglib_SOURCE_DIR}/taglib"
    "${lx_taglib_SOURCE_DIR}/taglib/toolkit" "${lx_taglib_BINARY_DIR}")
  target_link_libraries(lx_core PRIVATE tag mfplat mfreadwrite gdiplus shlwapi gdi32 user32)
  configure_file("${lx_utfcpp_SOURCE_DIR}/LICENSE" utf8cpp-LICENSE.txt COPYONLY)
  configure_file("${lx_taglib_SOURCE_DIR}/COPYING.MPL" TagLib-MPL.txt COPYONLY)
  FetchContent_Declare(lx_quickjs
    URL https://codeload.github.com/quickjs-ng/quickjs/tar.gz/refs/tags/v0.11.0
    URL_HASH SHA256=b456e6aa05522eed9cbf9dec1e947ba1ba6578fd09386391e581339ddabaa641
    SOURCE_SUBDIR no-tools
  )
  FetchContent_MakeAvailable(lx_quickjs)
  configure_file("${lx_quickjs_SOURCE_DIR}/LICENSE" QuickJS-LICENSE.txt COPYONLY)
  # Deliberately omit quickjs-libc, the CLI and std/os modules.
  add_library(lx_js STATIC
    ${lx_quickjs_SOURCE_DIR}/cutils.c
    ${lx_quickjs_SOURCE_DIR}/dtoa.c
    ${lx_quickjs_SOURCE_DIR}/libregexp.c
    ${lx_quickjs_SOURCE_DIR}/libunicode.c
    ${lx_quickjs_SOURCE_DIR}/quickjs.c)
  target_include_directories(lx_js SYSTEM PUBLIC ${lx_quickjs_SOURCE_DIR})
  target_compile_definitions(lx_js PRIVATE _GNU_SOURCE WIN32_LEAN_AND_MEAN _WIN32_WINNT=0x0A00)
  set(online_dir "${CMAKE_CURRENT_SOURCE_DIR}/native-desktop/src/online")
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${online_dir}/bridge.js" "${online_dir}/search.js")
  file(READ "${online_dir}/bridge.js" LX_BRIDGE)
  file(READ "${online_dir}/search.js" LX_SEARCH)
  configure_file("${online_dir}/scripts.h.in" online_scripts.h @ONLY)
  target_include_directories(lx_core PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
  target_sources(lx_core PRIVATE native-desktop/src/platform/windows/file_tags.cpp
    native-desktop/src/platform/windows/lyrics.cpp
    native-desktop/src/platform/windows/download_queue.cpp
    native-desktop/src/platform/windows/now_playing.cpp
    native-desktop/src/platform/windows/playback_log.cpp
    native-desktop/src/platform/windows/preferences.cpp
    native-desktop/src/platform/windows/wallpaper.cpp
    native-desktop/src/platform/windows/settings_view.cpp
    native-desktop/src/platform/windows/detail_view.cpp
    native-desktop/src/online/runtime.cpp native-desktop/src/online/transport.cpp
    native-desktop/src/audio/stream_player.cpp)
  target_link_libraries(lx_core PRIVATE propsys shell32 ole32 uuid lx_js winhttp bcrypt crypt32 ws2_32 mfplay mfuuid)
  enable_language(RC)
  set_source_files_properties(native-desktop/src/platform/windows/dialogs.rc PROPERTIES
    INCLUDE_DIRECTORIES "${CMAKE_CURRENT_SOURCE_DIR}/native-desktop/src/platform/windows"
    OBJECT_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/native-desktop/src/platform/windows/lx_light.ico")
  add_executable(lx-music WIN32
    native-desktop/src/app/main.cpp
    native-desktop/src/platform/windows/win32_app.cpp
    native-desktop/src/platform/windows/playlist_dialogs.cpp
    native-desktop/src/platform/windows/dialogs.rc
  )
  target_link_libraries(lx-music PRIVATE lx_core user32 gdi32 shell32 ole32 shlwapi comctl32 gdiplus)
  target_compile_definitions(lx-music PRIVATE LX_PLATFORM_WINDOWS=1 _WIN32_WINNT=0x0A00)
else()
  add_executable(lx-music native-desktop/src/app/main.cpp)
  target_compile_definitions(lx-music PRIVATE LX_PLATFORM_HEADLESS=1)
endif()
target_link_libraries(lx-music PRIVATE lx_core)
if(WIN32)
  target_link_libraries(lx-music PRIVATE mfplat mfreadwrite mfuuid winhttp uuid)
endif()
if(MINGW)
  target_link_options(lx-music PRIVATE -static -static-libgcc -static-libstdc++ $<$<CONFIG:Release>:-s>)
  set_target_properties(lx-music PROPERTIES OUTPUT_NAME "lx-music-native-win64")
endif()

if(LX_ENABLE_TESTS)
  enable_testing()
  add_executable(lx-core-tests
    native-desktop/tests/core_tests.cpp
  )
  target_link_libraries(lx-core-tests PRIVATE lx_core)
  if(MSVC)
    target_compile_options(lx-core-tests PRIVATE /UNDEBUG)
  else()
    target_compile_options(lx-core-tests PRIVATE -UNDEBUG)
  endif()
  add_test(NAME lx-core-tests COMMAND lx-core-tests)
  add_executable(lx-playlist-tests native-desktop/tests/playlist_tests.cpp)
  target_link_libraries(lx-playlist-tests PRIVATE lx_core)
  add_test(NAME lx-playlist-tests COMMAND lx-playlist-tests)
  add_executable(lx-playlist-actions-tests native-desktop/tests/playlist_actions_tests.cpp)
  target_link_libraries(lx-playlist-actions-tests PRIVATE lx_core)
  add_test(NAME lx-playlist-actions-tests COMMAND lx-playlist-actions-tests)
  add_executable(lx-layout-tests native-desktop/tests/layout_tests.cpp)
  target_include_directories(lx-layout-tests PRIVATE native-desktop/src)
  add_test(NAME lx-layout-tests COMMAND lx-layout-tests)
  if(WIN32)
    add_executable(lx-online-tests native-desktop/tests/online_tests.cpp)
    target_link_libraries(lx-online-tests PRIVATE lx_core)
    add_test(NAME lx-online-tests COMMAND lx-online-tests)
    add_executable(lx-settings-tests native-desktop/tests/settings_tests.cpp)
    target_link_libraries(lx-settings-tests PRIVATE lx_core)
    add_test(NAME lx-settings-tests COMMAND lx-settings-tests)
    # Opt-in Win32 interaction and rendering check with an isolated in-memory library.
    add_executable(lx-window-check EXCLUDE_FROM_ALL native-desktop/tests/window_check.cpp
      native-desktop/tests/tone_probe.cpp
      native-desktop/src/platform/windows/playlist_dialogs.cpp
      native-desktop/src/platform/windows/dialogs.rc)
    target_compile_definitions(lx-window-check PRIVATE LX_PLATFORM_WINDOWS=1 _WIN32_WINNT=0x0A00)
    target_link_libraries(lx-window-check PRIVATE lx_core user32 gdi32 shell32 ole32 shlwapi comctl32 gdiplus mfplat mfreadwrite)
    # Explicit network diagnostic. Never run third-party scripts in CTest/CI.
    add_executable(lx-source-probe EXCLUDE_FROM_ALL native-desktop/tests/source_probe.cpp
      native-desktop/tests/tone_probe.cpp)
    target_link_libraries(lx-source-probe PRIVATE lx_core mfplat mfreadwrite)
  endif()
endif()

include(GNUInstallDirs)
install(TARGETS lx-music RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})












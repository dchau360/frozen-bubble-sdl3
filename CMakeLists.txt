cmake_minimum_required(VERSION 3.13)

# Single source of truth for the version. Audit finding REL-004 recorded five
# distinct hand-maintained strings across build inputs (2.2.1, 2.4.9, v2.4.26,
# 2.4.27, 0.1.0), four of which reached a runtime or artifact surface — the
# in-game menu was showing v2.4.26 while the release was several versions on.
# Anything that can read CMake now derives its version from here.
#
# Two mirrors cannot: android/app/build.gradle (versionName/versionCode, which
# Android requires to advance per release) and the off-tag fallback in
# .github/workflows/build.yml. Both are listed in the release checklist in
# CLAUDE.md and must be bumped together with this line.
#
# iOS additionally needs Objective-C++ for src/platform_ios.mm. It is declared
# here rather than via a later enable_language(OBJCXX): enabling a language after
# project() leaves CMake without the compile and archive rules for it, which
# fails the generate step. CMAKE_SYSTEM_NAME is already readable at this point
# because the iOS build passes it on the command line.
set(FB_LANGUAGES CXX C)
if(CMAKE_SYSTEM_NAME STREQUAL "iOS")
    list(APPEND FB_LANGUAGES OBJCXX)
endif()
project(frozen-bubble-sdl3 VERSION 2.4.175 LANGUAGES ${FB_LANGUAGES})

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_LIST_DIR}/cmake")

# Emits build/compile_commands.json, the compilation database clangd (and
# similar tooling) needs to resolve this project's actual include paths --
# SDL3/SDL3_image/SDL3_ttf/SDL3_mixer come from Homebrew on macOS, from a
# source build under build/_deps in CI's Linux sanitizer job, and are found
# differently again on Windows -- nowhere a bare per-file heuristic could
# reliably guess. Without this, editor diagnostics fall back to a generic
# search path and misreport real headers ("SDL3/SDL.h file not found") and
# even parts of the standard library as missing. .clangd points at the
# `build` directory directly, so a plain `cmake -B build` configure is all
# an editor needs; no symlink to the repo root required.
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

set(DEFAULT_BUILD_TYPE "Release")
if(NOT CMAKE_CONFIGURATION_TYPES AND NOT (CMAKE_BUILD_TYPE OR DEFINED ENV{CMAKE_BUILD_TYPE}))
    message(STATUS "Setting build type to '${DEFAULT_BUILD_TYPE}' as none was specified.")
    set_property(CACHE CMAKE_BUILD_TYPE PROPERTY VALUE "${DEFAULT_BUILD_TYPE}")
endif()

if (("${CMAKE_CXX_COMPILER_ID}" MATCHES "GNU") OR ("${CMAKE_CXX_COMPILER_ID}" MATCHES "Clang"))
    add_compile_options(-Wall -Wextra -pedantic -Wno-pointer-arith)
endif()

# Which game to build. One engine ships as two games: Frozen Bubble (the
# default, all of its art in share/) and Boba Buster, whose art is not in this
# repository -- it lives in a separate private repo (boba-buster-assets) under
# its own license, laid over share/ at build time. FB_BRAND_ASSETS points at a
# checkout of it; its share/ mirrors this repo's share/, and any file there
# replaces the one here with the same path, everything else falling through to
# Frozen Bubble's. src/brand.h holds the names. See "Brands" in CLAUDE.md.
set(FB_BRAND "frozenbubble" CACHE STRING "Game to build: frozenbubble or boba")
set_property(CACHE FB_BRAND PROPERTY STRINGS frozenbubble boba)
set(FB_BRAND_ASSETS "" CACHE PATH
    "Checkout of the brand's art repo, whose share/ is laid over share/")
if(NOT FB_BRAND STREQUAL "frozenbubble" AND NOT FB_BRAND STREQUAL "boba")
    message(FATAL_ERROR "FB_BRAND must be frozenbubble or boba, not '${FB_BRAND}'")
endif()
if(FB_BRAND STREQUAL "boba")
    add_compile_definitions(FB_BRAND_BOBA)
endif()
message(STATUS "Brand: ${FB_BRAND}")

set(FB_BRAND_OVERLAY "")
if(FB_BRAND_ASSETS)
    if(NOT IS_DIRECTORY "${FB_BRAND_ASSETS}/share")
        message(FATAL_ERROR "FB_BRAND_ASSETS has no share/ directory: ${FB_BRAND_ASSETS}")
    endif()
    set(FB_BRAND_OVERLAY "${FB_BRAND_ASSETS}/share")
elseif(FB_BRAND STREQUAL "boba")
    # Lets anyone without the private art build and test the Boba code paths;
    # never ship this.
    message(WARNING "FB_BRAND=boba without FB_BRAND_ASSETS: building Boba Buster "
                    "with Frozen Bubble's art")
endif()

# Where the game finds its assets. With an overlay that is a merged copy in the
# build tree (staged by the fb-brand-assets target below), so every consumer of
# ASSET_PATH -- DATA_DIR, the WASM preload, the iOS bundle copy, install() and
# the tests -- picks up the brand's art without knowing it exists.
if(NOT DEFINED ASSET_PATH)
    if(FB_BRAND_OVERLAY)
        set(ASSET_PATH ${CMAKE_BINARY_DIR}/brand-share)
    else()
        set(ASSET_PATH ${CMAKE_SOURCE_DIR}/share)
    endif()
endif()
message("Asset path is: ${ASSET_PATH}")

if(IOS)
    # No system SDL exists for iOS, and a find_package() here would happily match
    # the host's macOS Homebrew build. Compile it from the pinned submodules.
    include(iOSDeps)
elseif(NOT EMSCRIPTEN)
    find_package(SDL3 REQUIRED)
    find_package(SDL3_image REQUIRED)
    find_package(SDL3_mixer REQUIRED)
    find_package(SDL3_ttf REQUIRED)
endif()

# Always build iniparser from the bundled source (vendored iniparser 4.x, MIT).
# Avoids silently preferring any system iniparser — the parser implementation
# the build uses is a property of the repository, not the host (IMP-023).
add_library(iniparser-static STATIC
    "${CMAKE_SOURCE_DIR}/third_party/iniparser/iniparser.c"
    "${CMAKE_SOURCE_DIR}/third_party/iniparser/dictionary.c"
)
target_include_directories(iniparser-static PUBLIC
    "${CMAKE_SOURCE_DIR}/third_party/iniparser"
)

# REQUIRED on find_package handles missing libraries

# fb-server is a desktop host process. iOS forbids fork/exec inside the app
# sandbox, so nothing could launch it even if it were built and bundled.
if(NOT WIN32 AND NOT MINGW AND NOT EMSCRIPTEN AND NOT IOS)
    add_subdirectory(server)
endif()

# Homebrew prefixes hold *macOS* headers. On an iOS build they would shadow the
# iPhoneOS SDK and produce a binary that links against the wrong platform, so
# this stays macOS-only rather than applying to every APPLE target.
if(APPLE AND NOT IOS)
    include_directories("/opt/homebrew/include")
    include_directories("/usr/local/include")
endif()

set(RES_FILES "")
if(WIN32 OR MINGW)
    set(RES_FILES share/icons/fb.rc)
    # A brand with its own icon gets an .rc pointing at it; windres resolves
    # the source fb.rc's relative path beside it, which is always ours.
    if(FB_BRAND_OVERLAY AND EXISTS "${FB_BRAND_OVERLAY}/icons/frozen-bubble.ico")
        file(TO_CMAKE_PATH "${FB_BRAND_OVERLAY}/icons/frozen-bubble.ico" FB_BRAND_ICO)
        file(WRITE "${CMAKE_BINARY_DIR}/fb-brand.rc"
             "IDI_ICON1 ICON DISCARDABLE \"${FB_BRAND_ICO}\"\n")
        set(RES_FILES "${CMAKE_BINARY_DIR}/fb-brand.rc")
    endif()
    set(CMAKE_RC_COMPILER_INIT windres)
    ENABLE_LANGUAGE(RC)
endif()

if(EMSCRIPTEN)
    # WASM: compile both files; networkclient.cpp guards TCP code with #ifndef __WASM_PORT__
    set(NETWORK_CLIENT_SRC src/networkclient.cpp src/networkclient_wasm.cpp)
else()
    set(NETWORK_CLIENT_SRC src/networkclient.cpp)
endif()

# iOS needs Objective-C++ for what the portable code cannot express:
# NSURLSession standing in for the desktop popen("curl ..."). OBJCXX is
# enabled in project() above.
if(IOS)
    set(PLATFORM_EXTRA_SRC src/platform_ios.mm)
else()
    set(PLATFORM_EXTRA_SRC "")
endif()

include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/CoreSources.cmake)

add_executable(frozen-bubble-sdl3
    src/main.cpp
    ${FROZEN_BUBBLE_CORE_SOURCES}
    ${RES_FILES}
)

set_property(TARGET frozen-bubble-sdl3 PROPERTY CXX_STANDARD 17)
# Boba Buster's desktop executable carries its own name. iOS names its binary
# below, and the web build keeps its file name for the page shell.
if(FB_BRAND STREQUAL "boba" AND NOT IOS AND NOT EMSCRIPTEN)
    set_target_properties(frozen-bubble-sdl3 PROPERTIES OUTPUT_NAME boba-buster)
endif()
set_property(TARGET frozen-bubble-sdl3 PROPERTY CXX_EXTENSIONS OFF)

if(EMSCRIPTEN)
    set_target_properties(frozen-bubble-sdl3 PROPERTIES SUFFIX ".html")
    # SDL3 port flags — compile step downloads port headers, link step bundles libs
    target_compile_options(frozen-bubble-sdl3 PRIVATE
        -Wno-experimental
        -sUSE_SDL=3
        -sUSE_SDL_IMAGE=3
        -sUSE_SDL_MIXER=3
        -sUSE_SDL_TTF=3
    )
    target_link_options(frozen-bubble-sdl3 PRIVATE
        --bind
        -Wno-experimental
        -sUSE_SDL=3
        -sUSE_SDL_IMAGE=3
        -sUSE_SDL_MIXER=3
        -sUSE_SDL_TTF=3
        -sALLOW_MEMORY_GROWTH=1
        -sDISABLE_EXCEPTION_CATCHING=0
        -sWASM=1
        -sINITIAL_MEMORY=16777216
        -lwebsocket.js
        -lidbfs.js
        "SHELL:-sENVIRONMENT=web"
        "SHELL:-sSDL3_IMAGE_FORMATS=['png','gif']"
        "SHELL:-sSDL3_MIXER_FORMATS=['ogg']"
        "SHELL:--pre-js ${CMAKE_SOURCE_DIR}/web/persistence.js"
        "SHELL:--preload-file ${ASSET_PATH}@/share"
        "SHELL:-sEXPORTED_RUNTIME_METHODS=['cwrap','ccall','setValue','getValue','UTF8ToString','stringToUTF8','FS']"
        "SHELL:--shell-file ${CMAKE_SOURCE_DIR}/web/shell.html"
    )
endif()

if(FB_BRAND_OVERLAY)
    # Re-run every build, so an edit in either tree reaches the next one; the
    # script copies only files whose timestamps changed.
    add_custom_target(fb-brand-assets ALL
        COMMAND ${CMAKE_COMMAND}
                -DSRC=${CMAKE_SOURCE_DIR}/share
                -DOVERLAY=${FB_BRAND_OVERLAY}
                -DDST=${ASSET_PATH}
                -P ${CMAKE_SOURCE_DIR}/cmake/StageBrandAssets.cmake
        COMMENT "Laying ${FB_BRAND} art over share/"
        VERBATIM)
    add_dependencies(frozen-bubble-sdl3 fb-brand-assets)
endif()

if(ANDROID)
    # Android TV build configuration
    target_compile_definitions(frozen-bubble-sdl3 PRIVATE __ANDROID_PORT__)
    # DATA_DIR not needed on Android - assets loaded via asset manager
elseif(IOS)
    # No DATA_DIR: assets resolve from SDL_GetBasePath() inside the .app bundle,
    # and a compile-time path baked in from this machine could only ever be wrong
    # on a device (the same trap REL-008 recorded for installed macOS builds).
    target_compile_definitions(frozen-bubble-sdl3 PRIVATE __IOS_PORT__)
elseif(EMSCRIPTEN)
    target_compile_definitions(frozen-bubble-sdl3 PRIVATE __WASM_PORT__ DATA_DIR=\"/share\")
else()
    target_compile_definitions(frozen-bubble-sdl3 PRIVATE DATA_DIR=\"${ASSET_PATH}\")
endif()

# Covers every platform built through this file, so the version shown in the
# menu matches the tag this was built from (REL-004). Android is the exception:
# it builds through android/app/CMakeLists.txt, which sets APP_VERSION itself
# from build.gradle's versionName.
target_compile_definitions(frozen-bubble-sdl3
    PRIVATE APP_VERSION=\"v${PROJECT_VERSION}\")

# SDL3 uses modern cmake targets — include dirs come from target properties

if(NOT EMSCRIPTEN)
    target_link_libraries(frozen-bubble-sdl3 PRIVATE
        SDL3::SDL3
        SDL3_image::SDL3_image
        SDL3_mixer::SDL3_mixer
        SDL3_ttf::SDL3_ttf
    )
endif()
target_link_libraries(frozen-bubble-sdl3 PRIVATE iniparser-static)

if(WIN32 OR MINGW)
    target_link_libraries(frozen-bubble-sdl3 PRIVATE ws2_32)
endif()

if(IOS)
    set(FB_IOS_EXECUTABLE "FrozenBubble")
    set(FB_IOS_BUNDLE_ID "org.frozenbubble.sdl3" CACHE STRING
        "iOS bundle identifier")
    configure_file("${CMAKE_SOURCE_DIR}/cmake/iOSInfo.plist.in"
                   "${CMAKE_BINARY_DIR}/Info.plist" @ONLY)

    # Off by default so a plain `cmake -B build-ios -G Ninja` (what
    # tools/build-ios.sh and CI both use) stays unsigned and installable on
    # any machine -- see docs/IOS.md. Turn this on for a local Xcode-generator
    # tree (e.g. build-ios-device/) you intend to install via Xcode's own
    # Signing & Capabilities pane, per that doc's "Xcode" bullet under
    # Installing.
    option(FB_IOS_XCODE_MANAGED_SIGNING
        "Let Xcode automatically manage code signing (Xcode generator only)" OFF)

    set_target_properties(frozen-bubble-sdl3 PROPERTIES
        OUTPUT_NAME "${FB_IOS_EXECUTABLE}"
        MACOSX_BUNDLE TRUE
        MACOSX_BUNDLE_INFO_PLIST "${CMAKE_BINARY_DIR}/Info.plist"
    )
    if(FB_IOS_XCODE_MANAGED_SIGNING)
        set_target_properties(frozen-bubble-sdl3 PROPERTIES
            XCODE_ATTRIBUTE_CODE_SIGN_STYLE "Automatic")
    else()
        # Unsigned by request. Left explicit so an Xcode-generator build does not
        # quietly pick up a development identity and produce an artifact that
        # only installs on the machine that built it.
        set_target_properties(frozen-bubble-sdl3 PROPERTIES
            XCODE_ATTRIBUTE_CODE_SIGNING_ALLOWED "NO"
            XCODE_ATTRIBUTE_CODE_SIGNING_REQUIRED "NO"
            XCODE_ATTRIBUTE_CODE_SIGN_IDENTITY "")
    endif()

    # $<TARGET_BUNDLE_CONTENT_DIR:> can't be resolved at CMake-configure time
    # under the Xcode generator (EFFECTIVE_PLATFORM_NAME/CONFIGURATION are
    # chosen in Xcode itself, per build), so CMake defers it to a shell
    # ${EFFECTIVE_PLATFORM_NAME} reference in the custom commands below -- but
    # VERBATIM (rightly, in general) escapes every $ in a COMMAND argument so
    # it reaches the shell as a literal rather than undergoing surprise
    # expansion, which here backslash-escapes the very reference that needed
    # to expand (confirmed by reading the generated .sh: it contains a
    # literal `\$`, never resolved, so the icon-compile step below always
    # failed with "CFBundleIconName missing" against a bogus literal-named
    # path). Passing the resolved-at-Xcode-runtime env vars directly as
    # arguments hits the same escaping; the wrapper scripts below sidestep it
    # by reading BUILT_PRODUCTS_DIR/WRAPPER_NAME from their own inherited
    # process environment instead, which Xcode always sets for a Run Script
    # phase's children regardless of how CMake escaped its argv. Ninja
    # (tools/build-ios.sh, CI) has none of this -- $<TARGET_BUNDLE_CONTENT_DIR:>
    # resolves correctly there -- so the scripts fall back to the passed
    # argument whenever those env vars are absent.
    add_custom_command(TARGET frozen-bubble-sdl3 POST_BUILD
        COMMAND "${CMAKE_SOURCE_DIR}/tools/ios-copy-assets.sh"
                "${CMAKE_COMMAND}"
                "${ASSET_PATH}"
                "$<TARGET_BUNDLE_CONTENT_DIR:frozen-bubble-sdl3>"
        COMMENT "Copying game assets into the app bundle"
        VERBATIM)

    # The home-screen icon has to be a compiled Assets.car; iOS 11 and later
    # ignore loose PNGs in the bundle. Only actool can build one, so it runs here
    # rather than being checked in.
    if(CMAKE_OSX_SYSROOT MATCHES "Simulator")
        set(FB_IOS_ACTOOL_PLATFORM "iphonesimulator")
    else()
        set(FB_IOS_ACTOOL_PLATFORM "iphoneos")
    endif()
    add_custom_command(TARGET frozen-bubble-sdl3 POST_BUILD
        COMMAND "${CMAKE_SOURCE_DIR}/tools/ios-appicon.sh"
                "${CMAKE_SOURCE_DIR}/ios/AppIcon.xcassets"
                "$<TARGET_BUNDLE_CONTENT_DIR:frozen-bubble-sdl3>"
                "${FB_IOS_ACTOOL_PLATFORM}"
                "${CMAKE_OSX_DEPLOYMENT_TARGET}"
                "${CMAKE_BINARY_DIR}/appicon"
        COMMENT "Compiling the app icon asset catalog"
        VERBATIM)
endif()

include(CTest)
# The test executables are host tools: ctest would have to run them on a device.
if(BUILD_TESTING AND NOT EMSCRIPTEN AND NOT ANDROID AND NOT IOS)
    find_package(Python3 COMPONENTS Interpreter REQUIRED)

    # Every test below that exercises real gameplay/menu code needs the full
    # game source list (FROZEN_BUBBLE_CORE_SOURCES, ~35 files) compiled with
    # FROZEN_BUBBLE_TEST_ACCESS. Each of the 8 such test executables used to
    # list that source list directly in its own add_executable() and repeat
    # the same compile definitions and link libraries, so a full rebuild
    # compiled the same ~35 files 8 separate times over -- once per test
    # binary. This one static library compiles them once; every test target
    # below links it instead.
    #
    # The production frozen-bubble-sdl3 target above stays a separate,
    # distinct compilation of the same source list: it must not carry
    # FROZEN_BUBBLE_TEST_ACCESS (which opens BubbleGame's private members to
    # test-only friend structs), so it cannot share this library.
    add_library(frozen-bubble-core-test STATIC
        ${FROZEN_BUBBLE_CORE_SOURCES}
    )
    set_property(TARGET frozen-bubble-core-test PROPERTY CXX_STANDARD 17)
    set_property(TARGET frozen-bubble-core-test PROPERTY CXX_EXTENSIONS OFF)
    target_include_directories(frozen-bubble-core-test PUBLIC src)
    target_compile_definitions(frozen-bubble-core-test PUBLIC
        FROZEN_BUBBLE_TEST_ACCESS
        DATA_DIR="${ASSET_PATH}"
        APP_VERSION="v${PROJECT_VERSION}"
    )
    target_link_libraries(frozen-bubble-core-test PUBLIC
        SDL3::SDL3
        SDL3_image::SDL3_image
        SDL3_mixer::SDL3_mixer
        SDL3_ttf::SDL3_ttf
        iniparser-static
    )
    if(WIN32 OR MINGW)
        target_link_libraries(frozen-bubble-core-test PUBLIC ws2_32)
    endif()

    add_executable(tournamentstate-test tests/tournamentstate_test.cpp src/tournamentstate.cpp)
    target_include_directories(tournamentstate-test PRIVATE src)
    target_compile_features(tournamentstate-test PRIVATE cxx_std_17)
    add_test(NAME tournamentstate-test COMMAND tournamentstate-test)

    add_executable(playeraccount-test tests/playeraccount_test.cpp)
    target_link_libraries(playeraccount-test PRIVATE frozen-bubble-core-test)
    target_compile_features(playeraccount-test PRIVATE cxx_std_17)
    add_test(NAME playeraccount-test COMMAND playeraccount-test)

    add_executable(weeklyboard-parse-test tests/weeklyboard_parse_test.cpp src/weeklyboard.cpp)
    target_include_directories(weeklyboard-parse-test PRIVATE src)
    target_compile_features(weeklyboard-parse-test PRIVATE cxx_std_17)
    add_test(NAME weeklyboard-parse-test COMMAND weeklyboard-parse-test)
    add_executable(worldboard-parse-test tests/worldboard_parse_test.cpp src/worldboard.cpp)
    target_include_directories(worldboard-parse-test PRIVATE src)
    target_compile_features(worldboard-parse-test PRIVATE cxx_std_17)
    add_test(NAME worldboard-parse-test COMMAND worldboard-parse-test)
    if(TARGET fb-server)
        add_test(NAME server-tournament-test COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/server_tournament_test.py $<TARGET_FILE:fb-server>)
        set_tests_properties(server-tournament-test PROPERTIES TIMEOUT 180)
    endif()

    add_executable(gameplay-rng-test tests/gameplay_rng_test.cpp)
    target_include_directories(gameplay-rng-test PRIVATE src)
    target_compile_features(gameplay-rng-test PRIVATE cxx_std_17)
    add_test(NAME gameplay-rng-test COMMAND gameplay-rng-test)

    # Lightweight, SDL-free codec test -- same pattern as gameplay-rng-test
    # above. Links only replay_format.cpp plus the test file itself, not the
    # full frozen-bubble-core-test library, since the codec has zero engine
    # dependency (see src/replay_format.h).
    add_executable(replay-format-test tests/replay_format_test.cpp src/replay_format.cpp)
    target_include_directories(replay-format-test PRIVATE src)
    target_compile_features(replay-format-test PRIVATE cxx_std_17)
    add_test(NAME replay-format-test COMMAND replay-format-test)

    add_executable(bubblegame-rules-test tests/bubblegame_rules_test.cpp)
    set_property(TARGET bubblegame-rules-test PROPERTY CXX_STANDARD 17)
    set_property(TARGET bubblegame-rules-test PROPERTY CXX_EXTENSIONS OFF)
    target_link_libraries(bubblegame-rules-test PRIVATE frozen-bubble-core-test)
    add_test(NAME bubblegame-rules-test COMMAND bubblegame-rules-test)

    add_executable(modern-theme-render-test tests/modern_theme_render_test.cpp)
    set_property(TARGET modern-theme-render-test PROPERTY CXX_STANDARD 17)
    set_property(TARGET modern-theme-render-test PROPERTY CXX_EXTENSIONS OFF)
    target_link_libraries(modern-theme-render-test PRIVATE frozen-bubble-core-test)
    add_test(NAME modern-theme-render-test COMMAND modern-theme-render-test)

    # High Scores row details: selecting an entry by tap or SPACE / Y and the
    # arrows, the details strip, and what ESC and a stray tap do meanwhile.
    add_executable(highscore-details-test tests/highscore_details_test.cpp)
    set_property(TARGET highscore-details-test PROPERTY CXX_STANDARD 17)
    set_property(TARGET highscore-details-test PROPERTY CXX_EXTENSIONS OFF)
    target_link_libraries(highscore-details-test PRIVATE frozen-bubble-core-test)
    add_test(NAME highscore-details-test COMMAND highscore-details-test)

    add_executable(sharp-text-test tests/sharp_text_test.cpp)
    set_property(TARGET sharp-text-test PROPERTY CXX_STANDARD 17)
    set_property(TARGET sharp-text-test PROPERTY CXX_EXTENSIONS OFF)
    target_link_libraries(sharp-text-test PRIVATE frozen-bubble-core-test)
    add_test(NAME sharp-text-test COMMAND sharp-text-test)

    add_executable(menu-theme-modern-test tests/menu_theme_modern_test.cpp)
    set_property(TARGET menu-theme-modern-test PROPERTY CXX_STANDARD 17)
    set_property(TARGET menu-theme-modern-test PROPERTY CXX_EXTENSIONS OFF)
    target_link_libraries(menu-theme-modern-test PRIVATE frozen-bubble-core-test)
    add_test(NAME menu-theme-modern-test COMMAND menu-theme-modern-test)

    add_executable(text-input-test tests/text_input_test.cpp)
    set_property(TARGET text-input-test PROPERTY CXX_STANDARD 17)
    set_property(TARGET text-input-test PROPERTY CXX_EXTENSIONS OFF)
    target_link_libraries(text-input-test PRIVATE frozen-bubble-core-test)
    add_test(NAME text-input-test COMMAND text-input-test)

    add_executable(shutdown-test tests/shutdown_test.cpp)
    set_property(TARGET shutdown-test PROPERTY CXX_STANDARD 17)
    set_property(TARGET shutdown-test PROPERTY CXX_EXTENSIONS OFF)
    target_link_libraries(shutdown-test PRIVATE frozen-bubble-core-test)
    add_test(NAME shutdown-hidden-overlay-test COMMAND shutdown-test)
    add_test(NAME shutdown-rendered-overlay-test COMMAND shutdown-test rendered)
    add_test(NAME shutdown-empty-test COMMAND shutdown-test empty)

    add_executable(controller-input-test tests/controller_input_test.cpp)
    set_property(TARGET controller-input-test PROPERTY CXX_STANDARD 17)
    set_property(TARGET controller-input-test PROPERTY CXX_EXTENSIONS OFF)
    target_link_libraries(controller-input-test PRIVATE frozen-bubble-core-test)
    add_test(NAME controller-input-test COMMAND controller-input-test)

    add_executable(bubbleai-test tests/bubbleai_test.cpp)
    set_property(TARGET bubbleai-test PROPERTY CXX_STANDARD 17)
    set_property(TARGET bubbleai-test PROPERTY CXX_EXTENSIONS OFF)
    target_link_libraries(bubbleai-test PRIVATE frozen-bubble-core-test)
    add_test(NAME bubbleai-test COMMAND bubbleai-test)

    add_executable(bot-play-test tests/bot_play_test.cpp)
    set_property(TARGET bot-play-test PROPERTY CXX_STANDARD 17)
    set_property(TARGET bot-play-test PROPERTY CXX_EXTENSIONS OFF)
    target_link_libraries(bot-play-test PRIVATE frozen-bubble-core-test)
    add_test(NAME bot-play-test COMMAND bot-play-test)

    add_executable(player-slot-position-test tests/player_slot_position_test.cpp)
    set_property(TARGET player-slot-position-test PROPERTY CXX_STANDARD 17)
    set_property(TARGET player-slot-position-test PROPERTY CXX_EXTENSIONS OFF)
    target_link_libraries(player-slot-position-test PRIVATE frozen-bubble-core-test)
    add_test(NAME player-slot-position-test COMMAND player-slot-position-test)

    add_executable(netbot-test
        tests/netbot_test.cpp
        src/netbot.cpp
        src/linetransport.cpp
    )
    set_property(TARGET netbot-test PROPERTY CXX_STANDARD 17)
    set_property(TARGET netbot-test PROPERTY CXX_EXTENSIONS OFF)
    target_include_directories(netbot-test PRIVATE src)
    target_link_libraries(netbot-test PRIVATE SDL3::SDL3)
    if(WIN32 OR MINGW)
        target_link_libraries(netbot-test PRIVATE ws2_32)
    endif()
    add_test(NAME netbot-test COMMAND netbot-test)

    add_executable(persistence-save-test tests/persistence_save_test.cpp)
    set_property(TARGET persistence-save-test PROPERTY CXX_STANDARD 17)
    set_property(TARGET persistence-save-test PROPERTY CXX_EXTENSIONS OFF)
    target_link_libraries(persistence-save-test PRIVATE frozen-bubble-core-test)
    add_test(NAME persistence-save-test COMMAND persistence-save-test)

    add_executable(localmultiplayer-settings-test tests/localmultiplayer_settings_test.cpp)
    set_property(TARGET localmultiplayer-settings-test PROPERTY CXX_STANDARD 17)
    set_property(TARGET localmultiplayer-settings-test PROPERTY CXX_EXTENSIONS OFF)
    target_link_libraries(localmultiplayer-settings-test PRIVATE frozen-bubble-core-test)
    add_test(NAME localmultiplayer-settings-test COMMAND localmultiplayer-settings-test)

    add_executable(sp-panel-labels-test tests/sp_panel_labels_test.cpp)
    set_property(TARGET sp-panel-labels-test PROPERTY CXX_STANDARD 17)
    set_property(TARGET sp-panel-labels-test PROPERTY CXX_EXTENSIONS OFF)
    target_link_libraries(sp-panel-labels-test PRIVATE frozen-bubble-core-test)
    add_test(NAME sp-panel-labels-test COMMAND sp-panel-labels-test)

    add_executable(menu-row-keys-test tests/menu_row_keys_test.cpp)
    set_property(TARGET menu-row-keys-test PROPERTY CXX_STANDARD 17)
    set_property(TARGET menu-row-keys-test PROPERTY CXX_EXTENSIONS OFF)
    target_link_libraries(menu-row-keys-test PRIVATE frozen-bubble-core-test)
    add_test(NAME menu-row-keys-test COMMAND menu-row-keys-test)

    add_executable(sp-name-prompt-test tests/sp_name_prompt_test.cpp)
    set_property(TARGET sp-name-prompt-test PROPERTY CXX_STANDARD 17)
    set_property(TARGET sp-name-prompt-test PROPERTY CXX_EXTENSIONS OFF)
    target_link_libraries(sp-name-prompt-test PRIVATE frozen-bubble-core-test)
    add_test(NAME sp-name-prompt-test COMMAND sp-name-prompt-test)

    add_executable(sp-menu-modern-test tests/sp_menu_modern_test.cpp)
    set_property(TARGET sp-menu-modern-test PROPERTY CXX_STANDARD 17)
    set_property(TARGET sp-menu-modern-test PROPERTY CXX_EXTENSIONS OFF)
    target_link_libraries(sp-menu-modern-test PRIVATE frozen-bubble-core-test)
    add_test(NAME sp-menu-modern-test COMMAND sp-menu-modern-test)

    add_executable(net-menus-classic-test tests/net_menus_classic_test.cpp)
    set_property(TARGET net-menus-classic-test PROPERTY CXX_STANDARD 17)
    set_property(TARGET net-menus-classic-test PROPERTY CXX_EXTENSIONS OFF)
    target_link_libraries(net-menus-classic-test PRIVATE frozen-bubble-core-test)
    add_test(NAME net-menus-classic-test COMMAND net-menus-classic-test)

    add_executable(players-panel-test tests/players_panel_test.cpp)
    set_property(TARGET players-panel-test PROPERTY CXX_STANDARD 17)
    set_property(TARGET players-panel-test PROPERTY CXX_EXTENSIONS OFF)
    target_link_libraries(players-panel-test PRIVATE frozen-bubble-core-test)
    add_test(NAME players-panel-test COMMAND players-panel-test)

    add_executable(menu-back-button-test tests/menu_back_button_test.cpp)
    set_property(TARGET menu-back-button-test PROPERTY CXX_STANDARD 17)
    set_property(TARGET menu-back-button-test PROPERTY CXX_EXTENSIONS OFF)
    target_link_libraries(menu-back-button-test PRIVATE frozen-bubble-core-test)
    add_test(NAME menu-back-button-test COMMAND menu-back-button-test)


    add_executable(ttftext-cache-test
        tests/ttftext_cache_test.cpp
        src/ttftext.cpp
        src/platform.cpp
    )
    set_property(TARGET ttftext-cache-test PROPERTY CXX_STANDARD 17)
    set_property(TARGET ttftext-cache-test PROPERTY CXX_EXTENSIONS OFF)
    target_include_directories(ttftext-cache-test PRIVATE src)
    target_compile_definitions(ttftext-cache-test PRIVATE
        DATA_DIR="${ASSET_PATH}"
        APP_VERSION="v${PROJECT_VERSION}"
    )
    target_link_libraries(ttftext-cache-test PRIVATE
        SDL3::SDL3
        SDL3_image::SDL3_image
        SDL3_ttf::SDL3_ttf
    )
    add_test(NAME ttftext-cache-test COMMAND ttftext-cache-test)

    add_executable(logger-priority-test
        tests/logger_priority_test.cpp
        src/logger.cpp
    )
    set_property(TARGET logger-priority-test PROPERTY CXX_STANDARD 17)
    set_property(TARGET logger-priority-test PROPERTY CXX_EXTENSIONS OFF)
    target_include_directories(logger-priority-test PRIVATE src)
    target_link_libraries(logger-priority-test PRIVATE SDL3::SDL3)
    add_test(NAME logger-priority-test COMMAND logger-priority-test)

    add_executable(statspanelcell-cache-test tests/statspanelcell_cache_test.cpp)
    set_property(TARGET statspanelcell-cache-test PROPERTY CXX_STANDARD 17)
    set_property(TARGET statspanelcell-cache-test PROPERTY CXX_EXTENSIONS OFF)
    target_link_libraries(statspanelcell-cache-test PRIVATE frozen-bubble-core-test)
    add_test(NAME statspanelcell-cache-test COMMAND statspanelcell-cache-test)

    add_executable(replay-session-test tests/replay_session_test.cpp)
    set_property(TARGET replay-session-test PROPERTY CXX_STANDARD 17)
    set_property(TARGET replay-session-test PROPERTY CXX_EXTENSIONS OFF)
    target_link_libraries(replay-session-test PRIVATE frozen-bubble-core-test)
    add_test(NAME replay-session-test COMMAND replay-session-test)

    # R3: real solo-Classic round captured live and replayed offline. Needs the
    # full headless SDL/core library (it drives a real BubbleGame with a
    # renderer), unlike the lightweight replay-format-test above.
    add_executable(bubblegame-replay-test tests/bubblegame_replay_test.cpp)
    set_property(TARGET bubblegame-replay-test PROPERTY CXX_STANDARD 17)
    set_property(TARGET bubblegame-replay-test PROPERTY CXX_EXTENSIONS OFF)
    target_link_libraries(bubblegame-replay-test PRIVATE frozen-bubble-core-test)
    add_test(NAME bubblegame-replay-test COMMAND bubblegame-replay-test)

    # R4a: the production recorder's hooks, driven by real rounds. Depends on
    # the same real-renderer library as bubblegame-replay-test above.
    add_executable(replay-recorder-test tests/replay_recorder_test.cpp)
    set_property(TARGET replay-recorder-test PROPERTY CXX_STANDARD 17)
    set_property(TARGET replay-recorder-test PROPERTY CXX_EXTENSIONS OFF)
    target_link_libraries(replay-recorder-test PRIVATE frozen-bubble-core-test)
    add_test(NAME replay-recorder-test COMMAND replay-recorder-test)

    # R4b: the on-disk rolling library and the Replay:KeepCount setting.
    add_executable(replay-library-test tests/replay_library_test.cpp)
    set_property(TARGET replay-library-test PROPERTY CXX_STANDARD 17)
    set_property(TARGET replay-library-test PROPERTY CXX_EXTENSIONS OFF)
    target_link_libraries(replay-library-test PRIVATE frozen-bubble-core-test)
    add_test(NAME replay-library-test COMMAND replay-library-test)

    # R4c: the playback viewer (ReplayPlayer), driving real recordings.
    add_executable(replay-player-test tests/replay_player_test.cpp)
    set_property(TARGET replay-player-test PROPERTY CXX_STANDARD 17)
    set_property(TARGET replay-player-test PROPERTY CXX_EXTENSIONS OFF)
    target_link_libraries(replay-player-test PRIVATE frozen-bubble-core-test)
    add_test(NAME replay-player-test COMMAND replay-player-test)

    # R4e: the platform file export/import seam's byte-level helpers and the
    # asynchronous Begin()/Poll() state machine, driven through the test-only
    # dialog-result simulation hooks (no real OS dialog under ctest).
    add_executable(platform-replay-file-test tests/platform_replay_file_test.cpp)
    set_property(TARGET platform-replay-file-test PROPERTY CXX_STANDARD 17)
    set_property(TARGET platform-replay-file-test PROPERTY CXX_EXTENSIONS OFF)
    target_link_libraries(platform-replay-file-test PRIVATE frozen-bubble-core-test)
    add_test(NAME platform-replay-file-test COMMAND platform-replay-file-test)

    add_executable(localmultiplayer-header-compile-test
        tests/localmultiplayer_header_compile_test.cpp
        src/localmultiplayer_settings.cpp
    )
    set_property(TARGET localmultiplayer-header-compile-test PROPERTY CXX_STANDARD 17)
    set_property(TARGET localmultiplayer-header-compile-test PROPERTY CXX_EXTENSIONS OFF)
    target_include_directories(localmultiplayer-header-compile-test PRIVATE src)
    target_link_libraries(localmultiplayer-header-compile-test PRIVATE
        SDL3::SDL3
        SDL3_image::SDL3_image
        SDL3_mixer::SDL3_mixer
        SDL3_ttf::SDL3_ttf
        iniparser-static
    )
    add_test(NAME localmultiplayer-header-compile-test
        COMMAND localmultiplayer-header-compile-test)

    add_executable(touch-letterbox-test
        tests/touch_letterbox_test.cpp
    )
    set_property(TARGET touch-letterbox-test PROPERTY CXX_STANDARD 17)
    set_property(TARGET touch-letterbox-test PROPERTY CXX_EXTENSIONS OFF)
    target_link_libraries(touch-letterbox-test PRIVATE SDL3::SDL3)
    add_test(NAME touch-letterbox-test COMMAND touch-letterbox-test)
    # Reports itself skipped where no video backend can be created at all,
    # rather than passing without having checked anything.
    set_tests_properties(touch-letterbox-test PROPERTIES SKIP_RETURN_CODE 77)

    add_executable(menu-touch-gesture-test tests/menu_touch_gesture_test.cpp)
    set_property(TARGET menu-touch-gesture-test PROPERTY CXX_STANDARD 17)
    set_property(TARGET menu-touch-gesture-test PROPERTY CXX_EXTENSIONS OFF)
    target_link_libraries(menu-touch-gesture-test PRIVATE frozen-bubble-core-test)
    add_test(NAME menu-touch-gesture-test COMMAND menu-touch-gesture-test)

    # Connect() against tests/fake_server.h's scripted awkward peers (late
    # banner, banner split across two segments, silent peer, refused port) --
    # none of which a real fb-server on localhost can produce.
    add_executable(netconnect-test tests/netconnect_test.cpp)
    set_property(TARGET netconnect-test PROPERTY CXX_STANDARD 17)
    set_property(TARGET netconnect-test PROPERTY CXX_EXTENSIONS OFF)
    target_include_directories(netconnect-test PRIVATE tests)
    target_link_libraries(netconnect-test PRIVATE frozen-bubble-core-test)
    add_test(NAME netconnect-test COMMAND netconnect-test)
    # POSIX sockets only; reports itself skipped elsewhere rather than passing
    # without having connected to anything.
    set_tests_properties(netconnect-test PROPERTIES SKIP_RETURN_CODE 77)

    add_executable(netview-test
        tests/netview_test.cpp
        src/netview.cpp
    )
    set_property(TARGET netview-test PROPERTY CXX_STANDARD 17)
    set_property(TARGET netview-test PROPERTY CXX_EXTENSIONS OFF)
    target_include_directories(netview-test PRIVATE src)
    add_test(NAME netview-test COMMAND netview-test)

    add_executable(netteams-test
        tests/netteams_test.cpp
        src/netteams.cpp
    )
    set_property(TARGET netteams-test PROPERTY CXX_STANDARD 17)
    set_property(TARGET netteams-test PROPERTY CXX_EXTENSIONS OFF)
    target_include_directories(netteams-test PRIVATE src)
    add_test(NAME netteams-test COMMAND netteams-test)

    add_test(NAME net-bots-test
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/net_bots_test.py)

    # Client half of the protocol-1.4 platform tag: pulling it back out of a
    # LIST entry without disturbing the geolocation sharing the same colons.
    # The server half is covered against the real binary by
    # server-platform-input-test.
    add_executable(list-platform-parse-test
        tests/list_platform_parse_test.cpp
    )
    set_property(TARGET list-platform-parse-test PROPERTY CXX_STANDARD 17)
    set_property(TARGET list-platform-parse-test PROPERTY CXX_EXTENSIONS OFF)
    target_link_libraries(list-platform-parse-test PRIVATE frozen-bubble-core-test)
    add_test(NAME list-platform-parse-test COMMAND list-platform-parse-test)

    add_executable(roundstats-color-test
        tests/roundstats_color_test.cpp
        src/roundstats_color.cpp
    )
    set_property(TARGET roundstats-color-test PROPERTY CXX_STANDARD 17)
    set_property(TARGET roundstats-color-test PROPERTY CXX_EXTENSIONS OFF)
    target_include_directories(roundstats-color-test PRIVATE src)
    add_test(NAME roundstats-color-test COMMAND roundstats-color-test)

    add_executable(teamclamp-test
        tests/teamclamp_test.cpp
    )
    set_property(TARGET teamclamp-test PROPERTY CXX_STANDARD 17)
    set_property(TARGET teamclamp-test PROPERTY CXX_EXTENSIONS OFF)
    target_include_directories(teamclamp-test PRIVATE src)
    target_link_libraries(teamclamp-test PRIVATE SDL3::SDL3)
    add_test(NAME teamclamp-test COMMAND teamclamp-test)

    # The other half of the Discord join-alert pipe from
    # server-discordalert-test below, and the only guard on what may actually
    # reach a channel: nick and servername both cross a trust boundary to get
    # into a message (servername is another operator's free-form config the
    # moment one webhook is shared -- see server/discord-relay/README.md), so
    # the escaping that stops a name injecting a link needs a test that fails
    # loudly if it is ever simplified away. Pure Python against relay.py, so
    # unlike its companion it needs no fb-server and runs on Windows too,
    # where fb-server is not built at all.
    add_test(NAME discord-relay-message-test
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/discord_relay_message_test.py)

    if(TARGET fb-server)
        add_test(NAME server-list-cap-test
            COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/server_list_cap_test.py $<TARGET_FILE:fb-server>)
        add_test(NAME server-bot-cap-test
            COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/server_bot_cap_test.py $<TARGET_FILE:fb-server>)
        add_test(NAME server-massleave-test
            COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/server_massleave_test.py $<TARGET_FILE:fb-server>)
        # Discord join-alert relay hookup: the join hook fires exactly once per
        # room join, with the joining player's IP and self-reported geolocation
        # (when there is one), with a UDP socket standing in for the relay
        # sidecar.
        add_test(NAME server-discordalert-test
            COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/server_discordalert_test.py $<TARGET_FILE:fb-server>)
        # Same 'F' sniff as the Discord RESULT alert above, but announcing to
        # the lobby (open_players) instead: win-count, top scorers, and a team
        # win's roster, as the actual "TALK: Server: ..." text an idle lobby
        # socket receives.
        add_test(NAME server-round-result-lobby-test
            COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/server_round_result_lobby_test.py $<TARGET_FILE:fb-server>)
        # Per-player platform (PLATFORM command) and input-device ('i' opcode)
        # tags: how they reach LIST without breaking the entry format older
        # clients parse, and how they reach the join/round-result datagrams.
        # Most of it is the mixed-version cases -- a client or server that
        # predates either tag has to stay indistinguishable from before.
        add_test(NAME server-platform-input-test
            COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/server_platform_input_test.py $<TARGET_FILE:fb-server>)
        # Browser players' country, from the X-Forwarded-For nginx adds and the
        # DB-IP CSV in FB_SERVER_GEOIP_FILE (server/geoip.c, ws.c).
        add_test(NAME server-web-country-test
            COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/server_web_country_test.py $<TARGET_FILE:fb-server>)
        # Weekly rankings (server/weeklystats.c): what a round records, bots
        # excluded; the WEEKLY lobby command; the weekly line on the Discord
        # JOIN datagram; and the daily / Monday-rollover LEADERBOARD post.
        add_executable(account-sign-tool tests/account_sign_tool.c)
        target_include_directories(account-sign-tool PRIVATE server)
        target_link_libraries(account-sign-tool PRIVATE monocypher)
        add_test(NAME server-weekly-test
            COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/server_weekly_test.py $<TARGET_FILE:fb-server>
                    $<TARGET_FILE:account-sign-tool>)
        # The game's NetworkClient signing in against a live fb-server.
        add_executable(account-signin-live-test tests/account_signin_live_test.cpp)
        target_link_libraries(account-signin-live-test PRIVATE frozen-bubble-core-test)
        target_compile_features(account-signin-live-test PRIVATE cxx_std_17)
        add_test(NAME account-signin-live-test
            COMMAND account-signin-live-test $<TARGET_FILE:fb-server>)
        set_tests_properties(account-signin-live-test PROPERTIES SKIP_RETURN_CODE 77)
        # The shared transport and a lobby bot's async join against a live
        # fb-server.
        add_executable(linetransport-live-test tests/linetransport_live_test.cpp)
        target_link_libraries(linetransport-live-test PRIVATE frozen-bubble-core-test)
        target_compile_features(linetransport-live-test PRIVATE cxx_std_17)
        add_test(NAME linetransport-live-test
            COMMAND linetransport-live-test $<TARGET_FILE:fb-server>)
        set_tests_properties(linetransport-live-test PROPERTIES SKIP_RETURN_CODE 77)
        # The game's worldscores module sending a run and reading the world
        # board back from a live fb-server.
        add_executable(worldscores-live-test tests/worldscores_live_test.cpp)
        target_link_libraries(worldscores-live-test PRIVATE frozen-bubble-core-test)
        target_compile_features(worldscores-live-test PRIVATE cxx_std_17)
        add_test(NAME worldscores-live-test
            COMMAND worldscores-live-test $<TARGET_FILE:fb-server>)
        set_tests_properties(worldscores-live-test PROPERTIES SKIP_RETURN_CODE 77)
        # Account sign-in (server/account.c): AUTH/AUTHSIG, a replayed or
        # forged signature, and the Discord join alert waiting for AUTHSIG.
        add_test(NAME server-account-test
            COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/server_account_test.py $<TARGET_FILE:fb-server>
                    $<TARGET_FILE:account-sign-tool>)
        # World board for single-player runs (server/hiscores.c): HISCORE
        # needs an account and range-checks, bests per track all-time and
        # this week, HISCORES lists, restart and week rollover.
        add_test(NAME server-hiscore-test
            COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/server_hiscore_test.py $<TARGET_FILE:fb-server>
                    $<TARGET_FILE:account-sign-tool>)
        # Account PINs (server/links.c): SETPIN, LINKPIN folding a device's
        # account into the PIN's, the wrong-guess limit, DELETEACCOUNT.
        add_test(NAME server-links-test
            COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/server_links_test.py $<TARGET_FILE:fb-server>
                    $<TARGET_FILE:account-sign-tool>)
        # Binds the hardcoded UDP discovery port, so it cannot run concurrently
        # with another fb-server; it skips when that port is already in use.
        add_test(NAME server-udp-probe-test
            COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/server_udp_probe_test.py $<TARGET_FILE:fb-server>)
        set_tests_properties(server-udp-probe-test PROPERTIES RUN_SERIAL TRUE)
        # Both detect the AddressSanitizer regressions they guard, so they skip
        # on a plain build rather than passing vacuously. Surface that as SKIPPED
        # instead of a green result that never ran anything.
        set_tests_properties(server-massleave-test server-udp-probe-test
            PROPERTIES SKIP_RETURN_CODE 77)
        # BUG-007: a peer that stops reading must not stall service to
        # everyone else. Unlike massleave/udp-probe this is a behavioral
        # regression test, not an ASan-only one -- it passes on a plain
        # build too -- but it floods real gameplay traffic and waits out
        # the output queue's age cap, so give it real headroom.
        add_test(NAME server-stall-test
            COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/server_stall_test.py $<TARGET_FILE:fb-server>)
        set_tests_properties(server-stall-test PROPERTIES TIMEOUT 120)
    endif()

    # Every test runs silent: menu tests play the real SFX through
    # AudioMixer, which otherwise comes out of the developer's speakers.
    get_property(_fb_all_tests DIRECTORY PROPERTY TESTS)
    set_property(TEST ${_fb_all_tests} APPEND PROPERTY ENVIRONMENT SDL_AUDIO_DRIVER=dummy)
endif()

# Installation configuration
if(CMAKE_INSTALL_PREFIX_INITIALIZED_TO_DEFAULT)
    if(APPLE)
        set(CMAKE_INSTALL_PREFIX "/usr/local" CACHE PATH "Install path prefix" FORCE)
    elseif(UNIX)
        set(CMAKE_INSTALL_PREFIX "/usr" CACHE PATH "Install path prefix" FORCE)
    endif()
endif()

# Nothing to install on iOS: the deliverable is the .app bundle itself, which
# already carries its assets, and CMake rejects a MACOSX_BUNDLE target given a
# RUNTIME destination anyway.
if(FB_BRAND STREQUAL "boba")
    set(FB_INSTALL_DATA_NAME boba-buster)
else()
    set(FB_INSTALL_DATA_NAME frozen-bubble)
endif()
if(NOT IOS)
    # Install executable
    install(TARGETS frozen-bubble-sdl3
        RUNTIME DESTINATION bin
        COMPONENT runtime
    )

    # Install game assets
    install(DIRECTORY ${ASSET_PATH}/
        DESTINATION share/${FB_INSTALL_DATA_NAME}
        COMPONENT assets
        PATTERN ".DS_Store" EXCLUDE
        PATTERN "*.md" EXCLUDE
    )
endif()

# Set asset path for installed version
if(CMAKE_INSTALL_PREFIX)
    set(INSTALLED_ASSET_PATH "${CMAKE_INSTALL_PREFIX}/share/${FB_INSTALL_DATA_NAME}")
    message(STATUS "Installed assets will be at: ${INSTALLED_ASSET_PATH}")
endif()

# Add uninstall target
if(NOT TARGET uninstall)
    configure_file(
        "${CMAKE_CURRENT_SOURCE_DIR}/cmake/cmake_uninstall.cmake.in"
        "${CMAKE_CURRENT_BINARY_DIR}/cmake_uninstall.cmake"
        IMMEDIATE @ONLY
    )
    add_custom_target(uninstall
        COMMAND ${CMAKE_COMMAND} -P ${CMAKE_CURRENT_BINARY_DIR}/cmake_uninstall.cmake
    )
endif()

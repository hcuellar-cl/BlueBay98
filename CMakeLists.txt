cmake_minimum_required(VERSION 3.20)
project(BlueBay98 VERSION 0.10.0 LANGUAGES C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

option(RG98_ENABLE_SANITIZERS "Enable ASan + UBSan for Debug verification" OFF)
set(RG98_FULL_CD_DIR "" CACHE PATH "Path to extracted Full CD rg98 data directory for ctest")
set(RG98_CD_AUDIO_DIR "" CACHE PATH "Path to extracted Redbook CD-DA WAV directory for ctest")

add_library(rg98_core STATIC
    src/pal/pal_vfs.c
    src/pal/pal_stubs.c
    src/pal/pal_audio_headless.c
    src/data/tables.c
    src/game/rng.c
    src/game/controls.c
    src/game/assets_pcx.c
    src/game/assets_bnk_spr.c
    src/game/assets_bod_cup.c
    src/game/assets_a60.c
    src/game/assets_dat.c
    src/game/render_3d.c
    src/game/sky.c
    src/game/preview_players.c
    src/game/camera.c
    src/game/ball_physics.c
    src/game/ai.c
    src/game/player_sim.c
    src/game/player_models.c
    src/game/net_stub.c
    src/game/audio_logic.c
    src/game/match.c
    src/game/tournament.c
    src/game/menu.c
    src/game/menu_season.c
    src/game/menu_pause.c
    src/game/menu_preview.c
    src/game/main_loop.c
)

target_include_directories(rg98_core PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_compile_options(rg98_core PRIVATE
    -Wall
    -Wextra
    -Werror
    -Wshadow
    -fno-common
    -Wstrict-prototypes
    -Wno-missing-field-initializers
)

if(RG98_ENABLE_SANITIZERS)
    target_compile_options(rg98_core PUBLIC -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer)
    target_link_options(rg98_core PUBLIC -fsanitize=address,undefined)
endif()

if(UNIX AND NOT APPLE)
    target_link_libraries(rg98_core PUBLIC m)
endif()

enable_testing()

function(rg98_add_test target_name src_file)
    add_executable(${target_name} ${src_file})
    if(ARGC GREATER 2)
        target_link_libraries(${target_name} PRIVATE ${ARGV2})
    else()
        target_link_libraries(${target_name} PRIVATE rg98_core)
    endif()
    target_compile_options(${target_name} PRIVATE -Wall -Wextra -Werror -Wstrict-prototypes)
    if(RG98_FULL_CD_DIR)
        target_compile_definitions(${target_name} PRIVATE RG98_DEFAULT_CD_DIR="${RG98_FULL_CD_DIR}")
    endif()
    if(RG98_CD_AUDIO_DIR)
        target_compile_definitions(${target_name} PRIVATE RG98_DEFAULT_AUDIO_DIR="${RG98_CD_AUDIO_DIR}")
    endif()
    add_test(NAME ${target_name} COMMAND ${target_name})
    # Tests that need the user's own game data exit 77 when it is not configured.
    set_tests_properties(${target_name} PROPERTIES SKIP_RETURN_CODE 77)
endfunction()

rg98_add_test(test_structs tests/test_structs.c)
rg98_add_test(test_rng_luts tests/test_rng_luts.c)
rg98_add_test(test_skinning tests/test_skinning.c)
rg98_add_test(test_sky tests/test_sky.c)
rg98_add_test(test_zbucket_order tests/test_zbucket_order.c)
rg98_add_test(test_assets_full_cd tests/test_assets_full_cd.c)
rg98_add_test(test_physics tests/test_physics.c)
rg98_add_test(test_ai_match tests/test_ai_match.c)
rg98_add_test(test_menu_tournament tests/test_menu_tournament.c)
rg98_add_test(test_headless_smoke tests/test_headless_smoke.c)
add_test(NAME test_full_demo COMMAND test_headless_smoke --full-demo)
set_tests_properties(test_full_demo PROPERTIES SKIP_RETURN_CODE 77)
add_test(NAME test_clean_tree
    COMMAND /bin/sh "${CMAKE_CURRENT_SOURCE_DIR}/tools/check_clean_tree.sh" "${CMAKE_CURRENT_SOURCE_DIR}")
set_tests_properties(test_clean_tree PROPERTIES SKIP_RETURN_CODE 77)

option(RG98_BUILD_SDL_APP "Build the SDL3 platform preview" OFF)
if(RG98_BUILD_SDL_APP)
    enable_language(OBJCXX)
    find_package(SDL3 CONFIG REQUIRED)
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS src/pal/materials.metal)
    file(READ src/pal/materials.metal RG_MATERIAL_SOURCE)
    configure_file(src/pal/material_source.h.in material_source.h @ONLY)
    add_library(rg98_metal STATIC src/pal/sdl_materials.mm)
    target_compile_features(rg98_metal PRIVATE cxx_std_17)
    target_compile_options(rg98_metal PRIVATE -fobjc-arc -Wall -Wextra -Werror)
    target_include_directories(rg98_metal PRIVATE ${CMAKE_CURRENT_BINARY_DIR})
    target_link_libraries(rg98_metal PUBLIC rg98_core SDL3::SDL3
        "-framework Metal" "-framework Foundation" "-framework QuartzCore")
    include(FetchContent)
    if(POLICY CMP0135)
        cmake_policy(SET CMP0135 NEW)
    endif()
    FetchContent_Declare(miniaudio
        URL https://codeload.github.com/mackron/miniaudio/tar.gz/refs/tags/0.11.23
        URL_HASH SHA256=1062155cc5882b55c48cb37f57a4dc783669e83ae0838535c62b206eeb1587a6
        SOURCE_SUBDIR no_cmake_project)
    FetchContent_MakeAvailable(miniaudio)
    add_library(rg98_native_audio OBJECT src/pal/native_audio.c src/pal/miniaudio_impl.c)
    target_include_directories(rg98_native_audio PUBLIC src/pal)
    target_include_directories(rg98_native_audio SYSTEM PRIVATE ${miniaudio_SOURCE_DIR})
    target_link_libraries(rg98_native_audio PUBLIC rg98_core)
    set_source_files_properties(src/pal/native_audio.c PROPERTIES
        COMPILE_OPTIONS "-Wall;-Wextra;-Werror;-Wstrict-prototypes")
    add_executable(rg98_sdl MACOSX_BUNDLE src/pal/sdl_app.c src/pal/sdl_scene.c src/pal/sdl_viewport.c src/pal/sdl_preview_input.c
        src/pal/sdl_preview_ui.c src/pal/sdl_menu_original.c src/pal/settings.c src/pal/sdl_key_bindings.c)
    set_target_properties(rg98_sdl PROPERTIES
        OUTPUT_NAME BlueBay98
        MACOSX_BUNDLE_GUI_IDENTIFIER io.github.hcuellar-cl.bluebay98
        MACOSX_BUNDLE_BUNDLE_NAME "BlueBay98"
        MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}"
        MACOSX_BUNDLE_BUNDLE_VERSION "${PROJECT_VERSION}")
    # App icon from the game's own rg986.ico (installed beside rg98.exe on the Full CD). It is
    # converted at build time from the user's data, so no original artwork enters the repository.
    set(RG98_ICON_SOURCE "${RG98_FULL_CD_DIR}/rg986.ico" CACHE FILEPATH
        "Windows icon (.ico) from the user's Full CD data used for the app bundle icon")
    if(EXISTS "${RG98_ICON_SOURCE}")
        find_package(Python3 COMPONENTS Interpreter REQUIRED)
        set(rg98_icns "${CMAKE_CURRENT_BINARY_DIR}/AppIcon.icns")
        add_custom_command(OUTPUT "${rg98_icns}"
            COMMAND Python3::Interpreter -I "${CMAKE_CURRENT_SOURCE_DIR}/tools/make_icns.py"
                "${RG98_ICON_SOURCE}" "${rg98_icns}"
            DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/tools/make_icns.py" "${RG98_ICON_SOURCE}"
            VERBATIM)
        set_source_files_properties("${rg98_icns}" PROPERTIES MACOSX_PACKAGE_LOCATION Resources GENERATED TRUE)
        target_sources(rg98_sdl PRIVATE "${rg98_icns}")
        set_target_properties(rg98_sdl PROPERTIES MACOSX_BUNDLE_ICON_FILE AppIcon)
    else()
        message(STATUS "RG98 app icon: ${RG98_ICON_SOURCE} not found, the bundle uses the default icon")
    endif()
    target_link_libraries(rg98_sdl PRIVATE rg98_metal rg98_native_audio)
    get_target_property(SDL3_LIBRARY_TYPE SDL3::SDL3 TYPE)
    if(SDL3_LIBRARY_TYPE STREQUAL "SHARED_LIBRARY")
        set_target_properties(rg98_sdl PROPERTIES SKIP_BUILD_RPATH TRUE)
        set_property(TARGET rg98_sdl APPEND PROPERTY LINK_DEPENDS
            "${CMAKE_CURRENT_SOURCE_DIR}/cmake/bundle_sdl.cmake")
        add_custom_command(TARGET rg98_sdl POST_BUILD
            COMMAND ${CMAKE_COMMAND}
                "-DSDL_DYLIB=$<TARGET_FILE:SDL3::SDL3>"
                "-DAPP_BUNDLE=$<TARGET_BUNDLE_DIR:rg98_sdl>"
                "-DAPP_EXECUTABLE=$<TARGET_FILE:rg98_sdl>"
                -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/bundle_sdl.cmake"
            VERBATIM)
    endif()
    if(SDL3_LIBRARY_TYPE STREQUAL "SHARED_LIBRARY")
        set(bundled_sdl "$<TARGET_FILE_NAME:SDL3::SDL3>")
    else()
        set(bundled_sdl "")
    endif()
    add_test(NAME test_arm64_bundle
        COMMAND ${CMAKE_COMMAND}
            "-DAPP_BUNDLE=$<TARGET_BUNDLE_DIR:rg98_sdl>"
            "-DAPP_EXECUTABLE=$<TARGET_FILE:rg98_sdl>"
            "-DBUNDLED_SDL=${bundled_sdl}"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/verify_bundle.cmake")
    rg98_add_test(test_native_audio tests/test_native_audio.c rg98_native_audio)
    rg98_add_test(test_sdl_input tests/test_sdl_input.c rg98_metal)
    target_sources(test_sdl_input PRIVATE src/pal/sdl_preview_input.c src/pal/sdl_viewport.c src/pal/sdl_key_bindings.c)
    target_include_directories(test_sdl_input PRIVATE src/pal)
    rg98_add_test(test_preview_settings tests/test_preview_settings.c)
    target_sources(test_preview_settings PRIVATE src/pal/settings.c)
    target_include_directories(test_preview_settings PRIVATE src/pal)
    if(APPLE)
        rg98_add_test(test_metal_order tests/test_metal_order.c rg98_metal)
        target_sources(test_metal_order PRIVATE
            src/pal/sdl_scene.c src/pal/sdl_viewport.c src/pal/sdl_preview_input.c src/pal/sdl_preview_ui.c src/pal/sdl_menu_original.c)
        add_executable(rg98_window_benchmark tests/test_metal_order.c
            src/pal/sdl_scene.c src/pal/sdl_viewport.c src/pal/sdl_preview_input.c src/pal/sdl_preview_ui.c src/pal/sdl_menu_original.c)
        target_link_libraries(rg98_window_benchmark PRIVATE rg98_metal rg98_native_audio)
        target_compile_options(rg98_window_benchmark PRIVATE -Wall -Wextra -Werror -Wstrict-prototypes)
        target_compile_definitions(rg98_window_benchmark PRIVATE
            RG98_WINDOW_BENCHMARK=1
            RG98_DEFAULT_CD_DIR="${RG98_FULL_CD_DIR}"
            RG98_DEFAULT_AUDIO_DIR="${RG98_CD_AUDIO_DIR}")
        target_include_directories(test_metal_order PRIVATE src/pal)
    endif()
    target_compile_options(rg98_sdl PRIVATE -Wall -Wextra -Werror -Wstrict-prototypes)
endif()

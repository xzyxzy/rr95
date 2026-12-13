cmake_minimum_required(VERSION 3.24)
project(rr95 VERSION 1.0.0 LANGUAGES C CXX ASM)
if(WIN32)
    enable_language(RC)
endif()

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS ON)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")

set(RR95_POSIX OFF)
if(UNIX AND NOT MINGW)
    set(RR95_POSIX ON)
    set(rr95_default_arch "x64")
else()
    set(rr95_default_arch "x86")
endif()
set(RR95_ARCH "${rr95_default_arch}" CACHE STRING "Target architecture (x86 or x64)")
set_property(CACHE RR95_ARCH PROPERTY STRINGS x86 x64)
if(RR95_POSIX)
    if(NOT RR95_ARCH STREQUAL "x64" OR NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
        message(FATAL_ERROR "POSIX builds use the 64-bit layouts: set RR95_ARCH to x64 with a 64-bit compiler.")
    endif()
elseif(NOT MINGW)
    message(FATAL_ERROR "rr95 requires MinGW-w64 on Windows; set RR95_ARCH to x86 or x64.")
elseif(RR95_ARCH STREQUAL "x86" AND NOT CMAKE_SIZEOF_VOID_P EQUAL 4)
    message(FATAL_ERROR "The x86 target requires 32-bit MinGW. Use cmake/toolchains/mingw-i686.cmake.")
elseif(RR95_ARCH STREQUAL "x64" AND NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(FATAL_ERROR "The x64 target requires 64-bit MinGW. Use cmake/toolchains/mingw-x86_64.cmake.")
elseif(NOT RR95_ARCH STREQUAL "x86" AND NOT RR95_ARCH STREQUAL "x64")
    message(FATAL_ERROR "Unsupported RR95_ARCH='${RR95_ARCH}'; choose x86 or x64.")
endif()

option(RR95_PORTABLE_GDI "Draw menus and text with rr95's portable GDI replacement instead of Windows GDI" OFF)

find_package(SDL3 3.4.20 CONFIG REQUIRED)

add_library(rr95_api INTERFACE)
target_include_directories(rr95_api INTERFACE "${PROJECT_SOURCE_DIR}/include")
if(RR95_POSIX)
    include(cmake/posix.cmake)
endif()

include(cmake/game_sources.cmake)
find_package(Python3 3.11 REQUIRED COMPONENTS Interpreter)
find_package(Git QUIET)

set(RR95_GENERATED_DIR "${CMAKE_BINARY_DIR}/generated")
set(RR95_BUILD_INFO_HEADER "${RR95_GENERATED_DIR}/rr95_build_info.h")
add_custom_target(rr95_build_info ALL
    COMMAND "${CMAKE_COMMAND}" -DOUTPUT=${RR95_BUILD_INFO_HEADER} -DVERSION=${PROJECT_VERSION}
        -DSOURCE_DIR=${PROJECT_SOURCE_DIR} -DGIT_EXECUTABLE=${GIT_EXECUTABLE}
        -P "${PROJECT_SOURCE_DIR}/cmake/build_info.cmake"
    BYPRODUCTS "${RR95_BUILD_INFO_HEADER}"
    VERBATIM
)
set(RR95_PORT_C_SOURCES ${RR95_GAME_C_SOURCES})
set(RR95_PORT_CXX_SOURCES ${RR95_GAME_CXX_SOURCES})
set(RR95_OVERRIDE_OWNER_SOURCES
    "${RR95_GAME_DIR}/BIKEMOVE.C"
    "${RR95_GAME_DIR}/HUD.C"
    "${RR95_GAME_DIR}/HUDDRAW.C"
    "${RR95_GAME_DIR}/NETSOCK.C"
    "${RR95_GAME_DIR}/RACEREPLICATION.C"
    "${RR95_GAME_DIR}/TEXSPAN.C"
    "${RR95_GAME_DIR}/TEXVIEW.C"
    "${RR95_GAME_DIR}/TILESTATE.C"
)
set(RR95_COMPAT_SOURCES
    "${PROJECT_SOURCE_DIR}/src/compat/texture_spans.c"
    "${PROJECT_SOURCE_DIR}/src/compat/fill_buffer.c"
    "${PROJECT_SOURCE_DIR}/src/compat/fork_profiles_i686.S"
    "${PROJECT_SOURCE_DIR}/src/compat/fork_profiles_layout.c"
)
set(RR95_GAME_FUNCTIONS "${CMAKE_CURRENT_BINARY_DIR}/game_functions")
execute_process(
    COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/scripts/game_functions.py"
        --root "${PROJECT_SOURCE_DIR}" --output "${RR95_GAME_FUNCTIONS}" --arch "${RR95_ARCH}"
    RESULT_VARIABLE functions_result OUTPUT_VARIABLE functions_output ERROR_VARIABLE functions_error
)
if(NOT functions_result EQUAL 0)
    message(FATAL_ERROR "Cutting test functions out of src/game failed: ${functions_error}")
endif()
string(STRIP "${functions_output}" functions_output)
message(STATUS "${functions_output}")
include("${RR95_GAME_FUNCTIONS}/sources.cmake")
set_source_files_properties(${RR95_JPEG_C_SOURCES} PROPERTIES COMPILE_DEFINITIONS RR95_JPEG_ABI=1)
set(RR95_BEHAVIOR_COMPAT_SOURCES ${RR95_COMPAT_SOURCES})
list(APPEND RR95_COMPAT_SOURCES
    "${PROJECT_SOURCE_DIR}/src/compat/lan_connect.c"
    "${PROJECT_SOURCE_DIR}/src/compat/course_tree_native.c"
    "${PROJECT_SOURCE_DIR}/src/compat/course_runtime_native.c"
    "${PROJECT_SOURCE_DIR}/src/compat/track_runtime_native.c")
if(RR95_ARCH STREQUAL "x64")
    list(REMOVE_ITEM RR95_COMPAT_SOURCES
        "${PROJECT_SOURCE_DIR}/src/compat/fork_profiles_i686.S"
        "${PROJECT_SOURCE_DIR}/src/compat/fork_profiles_layout.c")
    set(RR95_ANIMATION_NATIVE_SOURCES
        "${PROJECT_SOURCE_DIR}/src/compat/cans_native.c"
        "${PROJECT_SOURCE_DIR}/src/compat/rran_native.c")
    set(RR95_CEL_NATIVE_SOURCES
        "${PROJECT_SOURCE_DIR}/src/compat/cel_native.c"
        "${PROJECT_SOURCE_DIR}/src/compat/render_template_native.c"
        "${PROJECT_SOURCE_DIR}/src/compat/sprite_assets_native.c"
        "${PROJECT_SOURCE_DIR}/src/compat/texture_image_native.c")
    set(RR95_SPRITE_NATIVE_SOURCES ${RR95_ANIMATION_NATIVE_SOURCES} ${RR95_CEL_NATIVE_SOURCES}
        "${PROJECT_SOURCE_DIR}/src/compat/pglc_native.c")
    list(APPEND RR95_COMPAT_SOURCES "${PROJECT_SOURCE_DIR}/src/compat/fork_profiles.c"
        ${RR95_SPRITE_NATIVE_SOURCES} "${PROJECT_SOURCE_DIR}/src/compat/sprite_sheet_native.c"
        "${PROJECT_SOURCE_DIR}/src/compat/mids_native.c"
        "${PROJECT_SOURCE_DIR}/src/compat/screen_images_native.c"
        "${PROJECT_SOURCE_DIR}/src/compat/animation_archive_native.c"
        "${PROJECT_SOURCE_DIR}/src/compat/traffic_art_native.c"
        "${PROJECT_SOURCE_DIR}/src/compat/scene_art_native.c"
        "${PROJECT_SOURCE_DIR}/src/compat/racer_data_native.c"
        "${PROJECT_SOURCE_DIR}/src/compat/course_assets_native.c"
        "${PROJECT_SOURCE_DIR}/src/compat/maf_tree_native.c"
        "${PROJECT_SOURCE_DIR}/src/compat/maf_family_native.c"
        "${PROJECT_SOURCE_DIR}/src/compat/maf_runtime_native.c")
    foreach(swap "RSRC.C;archive_native.c" "POOL.C;pool_native.c")
        list(GET swap 0 game)
        list(GET swap 1 native)
        list(FIND RR95_PORT_C_SOURCES "${RR95_GAME_DIR}/${game}" index)
        list(REMOVE_AT RR95_PORT_C_SOURCES ${index})
        list(INSERT RR95_PORT_C_SOURCES ${index} "${PROJECT_SOURCE_DIR}/src/compat/${native}")
    endforeach()
endif()
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
    "${PROJECT_SOURCE_DIR}/scripts/game_functions.py"
    "${PROJECT_SOURCE_DIR}/tests/game_functions.txt"
    "${PROJECT_SOURCE_DIR}/upstream/rr95-files.txt"
    "${PROJECT_SOURCE_DIR}/cmake/game_sources.cmake"
    ${RR95_GAME_C_SOURCES} ${RR95_GAME_CXX_SOURCES}
)
set_source_files_properties(${RR95_PORT_C_SOURCES} PROPERTIES LANGUAGE C)
set_source_files_properties(${RR95_PORT_CXX_SOURCES} PROPERTIES LANGUAGE CXX)

function(rr95_configure_sdk_headers target)
    if(RR95_ARCH STREQUAL "x64")
        target_compile_options(${target} PRIVATE
            "SHELL:-include \"${PROJECT_SOURCE_DIR}/src/compat/windows_sdk_layouts.h\"")
    endif()
endfunction()

function(rr95_configure_game_objects target)
    rr95_configure_sdk_headers(${target})
    target_include_directories(${target} PRIVATE "${RR95_GAME_DIR}" "${PROJECT_SOURCE_DIR}/src/compat")
    target_compile_definitions(${target} PRIVATE
        WIN32 _WINDOWS CINTERFACE COBJMACROS
        DIRECTDRAW_VERSION=0x0300 DIRECTSOUND_VERSION=0x0300
    )
    target_compile_options(${target} PRIVATE
        -Wall -Wextra -Wno-unknown-pragmas -fno-strict-aliasing -fwrapv
        -ffunction-sections -fdata-sections
        -include "${PROJECT_SOURCE_DIR}/src/compat/jpeg_helpers_abi.h"
    )
endfunction()

add_library(rr95_port_overrides OBJECT EXCLUDE_FROM_ALL
    ${RR95_OVERRIDE_OWNER_SOURCES} ${RR95_COMPAT_SOURCES}
)
rr95_configure_game_objects(rr95_port_overrides)
target_link_libraries(rr95_port_overrides PRIVATE rr95_api)
add_custom_target(rr95_compiler_checks DEPENDS rr95_port_overrides)

# Keep full object compilation selectable independently of the test executables.
set(game_sources ${RR95_PORT_C_SOURCES} ${RR95_PORT_CXX_SOURCES})
list(REMOVE_ITEM game_sources ${RR95_OVERRIDE_OWNER_SOURCES})
add_library(rr95_game OBJECT EXCLUDE_FROM_ALL
    ${game_sources} $<TARGET_OBJECTS:rr95_port_overrides>
)
rr95_configure_game_objects(rr95_game)
add_custom_target(rr95_full_compiler_checks DEPENDS rr95_game rr95_port_overrides)

# Preserve the imported version metadata apart from the target-specific file description.
set(version_source "${RR95_GAME_DIR}/VERSION.RC")
set(version_resource "${RR95_GENERATED_DIR}/rr95_version.rc")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${version_source}")
file(READ "${version_source}" version_info)
string(REPLACE "VALUE \"FileDescription\", \"Road Rash for Windows 95 Executable\""
    "VALUE \"FileDescription\", \"rr95 ${RR95_ARCH} Executable\"" version_info_arch "${version_info}")
if(version_info_arch STREQUAL version_info)
    message(FATAL_ERROR "Expected FileDescription not found in ${version_source}")
endif()
file(GENERATE OUTPUT "${version_resource}" CONTENT "${version_info_arch}")

if(RR95_POSIX)
    rr95_posix_resources(rr95_resources)
else()
    add_library(rr95_resources OBJECT src/compat/rr95_resources.rc)
    target_include_directories(rr95_resources PRIVATE "${RR95_GENERATED_DIR}" "${PROJECT_SOURCE_DIR}/assets" "${RR95_GAME_DIR}")
    set_source_files_properties(src/compat/rr95_resources.rc PROPERTIES OBJECT_DEPENDS "${PROJECT_SOURCE_DIR}/assets/rr95.ico;${version_resource}")
endif()

function(rr95_configure_executable target)
    if(RR95_POSIX)
        target_link_libraries(${target} PRIVATE rr95_posix)
        # The player gets libSDL3 beside the program, the same layout as SDL3.dll on Windows.
        set_target_properties(${target} PROPERTIES BUILD_WITH_INSTALL_RPATH ON INSTALL_RPATH "\$ORIGIN")
        target_link_options(${target} PRIVATE -static-libgcc -static-libstdc++)
        rr95_stage_sdl3(${target})
    else()
        # Include the thread runtime too when MinGW uses the POSIX threading model.
        target_link_options(${target} PRIVATE -static)
    endif()
endfunction()

function(rr95_stage_sdl3 target)
    if(RR95_POSIX)
        set(library "$<TARGET_SONAME_FILE:SDL3::SDL3>")
    else()
        set(library "$<TARGET_FILE:SDL3::SDL3>")
    endif()
    add_custom_command(TARGET ${target} POST_BUILD
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${library}" "$<TARGET_FILE_DIR:${target}>"
        VERBATIM)
endfunction()

add_library(rr95_settings STATIC src/settings/settings_ini.c src/settings/settings_schema.c src/settings/display_settings.c
    src/settings/feature_flags.c)
target_link_libraries(rr95_settings PUBLIC rr95_api)
target_compile_options(rr95_settings PRIVATE -Wall -Wextra -Wpedantic -Werror)

add_library(rr95_port_core STATIC src/renderer/pixel_convert.c src/renderer/side_blur.c src/renderer/wide_layout.c src/renderer/sky_layer.c src/renderer/haze_layer.c src/renderer/twin.c src/renderer/detail_art.c src/renderer/full_color_picture.c src/platform/window_place.c src/shim/keymap.c src/shim/registry_defaults.c src/shim/pad_map.c src/shim/input_source.c
    src/audio/mixer.c src/audio/ps1_spu.c src/app/game_folder.c src/audio/midi_stream.c src/video/avi.c src/video/clip_clock.c
    src/video/cinepak.c src/video/ima_adpcm.c src/video/video_decoder.c src/features/opponents_grid.c
    src/renderer/course_map_shape.c src/renderer/course_map_smooth.c)
target_link_libraries(rr95_port_core PUBLIC rr95_api rr95_settings)
target_compile_options(rr95_port_core PRIVATE -Wall -Wextra -Wpedantic -Werror)

if(MINGW)
    get_filename_component(rr95_cc_dir "${CMAKE_C_COMPILER}" DIRECTORY)
    list(PREPEND CMAKE_PREFIX_PATH "${rr95_cc_dir}/../opt")
endif()
find_package(LibLZMA REQUIRED)
add_library(rr95_gdi STATIC src/compat/gdi_native.c src/compat/gdi_text.c src/compat/gdi_fonts.c
    src/compat/gdi_truetype.c src/compat/gdi_symbols.c)
target_link_libraries(rr95_gdi PUBLIC LibLZMA::LibLZMA)
if(MINGW)
    target_compile_definitions(rr95_gdi PUBLIC LZMA_API_STATIC)
endif()
target_compile_options(rr95_gdi PRIVATE -Wall -Wextra -Wpedantic -Werror)
if(RR95_POSIX)
    # Like Windows GDI, the layer allocates outside the program's C library heap, and it opens its
    # files through the POSIX layer's path translation.
    target_compile_options(rr95_gdi PRIVATE -include "${RR95_POSIX_DIR}/system_alloc.h")
    target_link_libraries(rr95_gdi PUBLIC rr95_posix)
endif()

if(NOT RR95_POSIX)
    # Bakes the Windows font file from real Windows GDI.
    add_executable(rr95_fontbake tools/fontbake/fontbake.c tools/fontbake/fontbake_core.c)
    set_target_properties(rr95_fontbake PROPERTIES OUTPUT_NAME "rr95-fontbake")
    target_link_libraries(rr95_fontbake PRIVATE rr95_gdi gdi32 user32)
    target_compile_options(rr95_fontbake PRIVATE -Wall -Wextra -Werror)
    rr95_configure_executable(rr95_fontbake)
endif()

add_library(rr95_music_codecs STATIC src/audio/rrm.c src/audio/mp3.c)
target_link_libraries(rr95_music_codecs PUBLIC rr95_api)
target_compile_options(rr95_music_codecs PRIVATE -Wall -Wextra -Werror)

if(NOT RR95_POSIX)
    add_executable(rrm_convert tools/rrm/convert.c)
    set_target_properties(rrm_convert PROPERTIES OUTPUT_NAME "rrm-convert")
    target_link_libraries(rrm_convert PRIVATE rr95_music_codecs)
    target_compile_options(rrm_convert PRIVATE -Wall -Wextra -Werror)
    target_link_options(rrm_convert PRIVATE -municode)
    rr95_configure_executable(rrm_convert)
endif()

if(RR95_POSIX)
    add_library(rr95_mp4 STATIC src/platform/posix/mp4_none.c)
    target_link_libraries(rr95_mp4 PUBLIC rr95_api)
    target_compile_options(rr95_mp4 PRIVATE -Wall -Wextra -Werror)
else()
    add_library(rr95_mp4 STATIC src/platform/windows/mp4_mf.c)
    target_link_libraries(rr95_mp4 PUBLIC rr95_api mfuuid ole32)
    # CoIncrementMTAUsage/CoDecrementMTAUsage require the Windows 8 declarations.
    # MinGW's default API level differs between its x86 and x64 distributions.
    target_compile_definitions(rr95_mp4 PRIVATE _WIN32_WINNT=0x0602)
    target_compile_options(rr95_mp4 PRIVATE -Wall -Wextra -Werror -Wno-cast-function-type)
endif()

add_library(rr95_sdl3_backend STATIC src/platform/sdl3/platform_sdl3.c src/platform/sdl3/renderer_sdl3.c
    src/platform/sdl3/renderer_sdl3_wide.c src/platform/sdl3/renderer_sdl3_sky.c src/platform/sdl3/audio_sdl3.c
    src/platform/sdl3/art_png_sdl3.c)
target_link_libraries(rr95_sdl3_backend PUBLIC rr95_api rr95_port_core SDL3::SDL3)
target_compile_options(rr95_sdl3_backend PRIVATE -Wall -Wextra -Werror)

# Object files, not an archive: their import slots (__imp__Name@N on x86,
# __imp_Name on x64) must win over system imports for every game call site.
add_library(rr95_shim OBJECT
    src/shim/shim_core.c src/shim/shim_window.c src/shim/shim_ddraw.c src/shim/shim_registry.c
    src/shim/shim_media.c src/shim/shim_joystick.c src/shim/shim_audio.c src/shim/shim_dsound.c src/shim/shim_midi.c
    src/features/fast_midi_changes.c src/features/skip_music_silence.c src/shim/midi_native.c src/shim/shim_mci.c src/shim/shim_sync.c src/compat/excluded_units.c src/compat/excluded_serial.cpp src/compat/race_close.c
    src/compat/race_autopilot.c src/compat/pad_controls.c src/app/main.c src/app/folder_picker.c
    src/app/display_options.c src/app/display_menu.c src/app/display_strings.c src/features/language.c src/features/units.c
    src/features/anniversary_videos.c src/features/showroom_videos.c src/features/jessie_video_audio.c
    src/features/widescreen.c src/features/race_resolution.c src/features/full_color_pictures.c src/features/feature_files.c src/features/sharp_text.c src/features/options_shadow.c src/features/options_categories.c src/features/menu_help_shadow.c src/app/window_memory.c
    src/features/bike_colors.c src/features/bike_colors_saturn.c src/features/clouds.c src/features/clouds_race.c src/features/full_color_sky.c
    src/features/sky_gradient.c src/features/race_picture.c src/features/bike_shadows.c src/features/distance_haze.c src/features/distance_haze_race.c src/features/full_color_twin.c
    src/features/race_music.c src/features/ps1_music.c src/features/ps1_engines.c src/features/rev_at_start.c src/features/siren_3do.c src/features/hq_music.c src/features/hq_effects.c src/shim/shim_mmio.c
    src/features/skip_intro_credits.c src/features/background_audio.c src/features/background_play.c src/features/opponents.c
    src/features/opponents_race.c src/features/rider_names.c src/features/rider_paint.c src/features/race_detail.c src/features/draw_distance.c src/features/cop_frequency.c src/features/cop_frequency_race.c
    src/features/cop_aggression.c src/features/cop_aggression_race.c
    src/features/rider_aggression.c src/features/rider_aggression_race.c src/features/klub_grudge.c src/features/lean_fix.c
    src/features/fork_cop_fix.c src/features/city_pedestrian_fix.c src/features/punch_shadow_fix.c src/features/building_end_faces.c src/features/bike_menu_order.c
    src/features/odometer.c
    src/features/far_texture_colors.c src/features/far_texture_colors_race.c
    src/features/symmetric_steering.c src/features/restroom_pictures.c src/features/menu_navigation.c src/features/sound_mix.c src/features/gamepad_glyphs.c
    src/features/ps1_controls.c src/features/vibration.c src/features/taunt.c src/features/cd_player.c src/features/cd_player_logic.c src/features/race_pause_controls.c src/features/native_120hz.c src/features/frame_limit.c src/features/vsync.c
    src/features/build_info.c src/features/save_slots.c src/features/panel_kit.c src/features/panel_input.c src/features/save_screen.c src/features/grudges.c src/features/grudge_sheet.c
    src/features/rider_livery.c src/features/rider_colors.c src/features/rider_colors_race.c src/features/rider_colors_screen.c
    src/features/achievements.c src/features/achievements_race.c src/features/achievements_runtime.c src/features/achievements_screen.c
    src/features/lan_adapter.c src/features/lan_lobby.c src/features/lan_lobby_screen.c src/features/course_map.c
    src/features/course_map_layer.c
)
target_link_libraries(rr95_shim PRIVATE rr95_api SDL3::SDL3)
target_include_directories(rr95_shim PRIVATE "${RR95_GAME_DIR}" "${RR95_GENERATED_DIR}")
# POSIX builds always draw through the portable layer; its GDI entry points come with rr95_posix.
if(RR95_PORTABLE_GDI OR RR95_POSIX)
    target_sources(rr95_shim PRIVATE src/features/menu_fonts.c)
    target_compile_definitions(rr95_shim PRIVATE RR95_PORTABLE_GDI)
    target_compile_definitions(rr95_settings PRIVATE RR95_PORTABLE_GDI)
    if(NOT RR95_POSIX)
        target_sources(rr95_shim PRIVATE src/shim/shim_gdi.c)
    endif()
endif()
add_dependencies(rr95_shim rr95_build_info)
target_compile_definitions(rr95_shim PRIVATE
    WIN32 _WINDOWS CINTERFACE COBJMACROS DIRECTDRAW_VERSION=0x0300 DIRECTSOUND_VERSION=0x0300)
target_compile_options(rr95_shim PRIVATE -Wall -Wextra -Werror -Wno-cast-function-type)
rr95_configure_sdk_headers(rr95_shim)
set_source_files_properties(src/features/native_120hz.c PROPERTIES COMPILE_OPTIONS "-fwrapv;-fno-strict-aliasing")

add_executable(rr95 WIN32
    $<TARGET_OBJECTS:rr95_shim> $<TARGET_OBJECTS:rr95_game> $<TARGET_OBJECTS:rr95_port_overrides>
    $<TARGET_OBJECTS:rr95_resources>
)
set_target_properties(rr95 PROPERTIES LINKER_LANGUAGE CXX)
target_link_libraries(rr95 PRIVATE rr95_sdl3_backend rr95_settings rr95_port_core rr95_mp4 rr95_music_codecs rr95_gdi
    gdi32 user32 winmm msacm32 ws2_32 iphlpapi comctl32)
rr95_configure_executable(rr95)
rr95_stage_sdl3(rr95)
if(TARGET rr95_soundfont)
    add_dependencies(rr95 rr95_soundfont)
endif()
add_custom_command(TARGET rr95 POST_BUILD
    COMMAND "${CMAKE_COMMAND}" -E copy_directory "${PROJECT_SOURCE_DIR}/assets/rr95data"
        "$<TARGET_FILE_DIR:rr95>/rr95data"
    VERBATIM
)

function(rr95_add_unit_test target)
    cmake_parse_arguments(PARSE_ARGV 1 test "GAME_OBJECTS" "NAME" "SOURCES;LIBRARIES;OPTIONS;ARGS")
    add_executable(${target} ${test_SOURCES})
    if(test_GAME_OBJECTS)
        rr95_configure_game_objects(${target})
    endif()
    if(test_OPTIONS)
        target_compile_options(${target} PRIVATE ${test_OPTIONS})
    elseif(NOT test_GAME_OBJECTS)
        target_compile_options(${target} PRIVATE -Wall -Wextra -Werror)
    endif()
    if(test_LIBRARIES)
        target_link_libraries(${target} PRIVATE ${test_LIBRARIES})
    endif()
    rr95_configure_executable(${target})
    if("SDL3::SDL3" IN_LIST test_LIBRARIES OR "rr95_sdl3_backend" IN_LIST test_LIBRARIES)
        rr95_stage_sdl3(${target})
    endif()
    add_test(NAME ${test_NAME} COMMAND ${target} ${test_ARGS})
    set_property(TARGET ${target} PROPERTY RR95_TEST_NAME ${test_NAME})
    set_property(GLOBAL APPEND PROPERTY RR95_UNIT_TESTS ${target})
endfunction()

include(CTest)
if(BUILD_TESTING)
    add_library(rr95_header_checks OBJECT)
    target_link_libraries(rr95_header_checks PRIVATE rr95_api)
    target_compile_options(rr95_header_checks PRIVATE -Wall -Wextra -Wpedantic -Werror)
    foreach(header status keycodes pad platform renderer settings audio)
        foreach(language c cpp)
            set(path "${CMAKE_CURRENT_BINARY_DIR}/header_checks/${header}.${language}")
            file(GENERATE OUTPUT "${path}" CONTENT
                "#include <rr95/${header}.h>\n#if defined(_WINDOWS_) || defined(SDL_MAJOR_VERSION)\n#error Public headers must not import Windows or SDL\n#endif\n")
            target_sources(rr95_header_checks PRIVATE "${path}")
        endforeach()
    endforeach()

    rr95_add_unit_test(rr95_contract_tests NAME contracts SOURCES tests/contracts.c tests/contracts.cpp
        LIBRARIES rr95_api OPTIONS -Wall -Wextra -Wpedantic -Werror)
    target_compile_definitions(rr95_contract_tests PRIVATE RR95_EXPECTED_POINTER_SIZE=${CMAKE_SIZEOF_VOID_P})

    # The original instructions can only be checked against on an x86 CPU.
    if(CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86|i[3-6]86|x86_64|AMD64|amd64)$")
        set(fixed_math_reference tests/x86_math_reference.S)
    else()
        set(fixed_math_reference)
    endif()
    rr95_add_unit_test(rr95_fixed_math_tests NAME fixed_math
        SOURCES tests/fixed_math.c ${fixed_math_reference})
    set_tests_properties(fixed_math PROPERTIES TIMEOUT 120)
    rr95_add_unit_test(rr95_shim_import_slot_tests NAME shim_import_slots
        SOURCES tests/shim_import_slots.c LIBRARIES rr95_api)
    rr95_add_unit_test(rr95_fork_profile_tests NAME fork_profiles
        SOURCES tests/fork_profiles.c src/compat/fork_profiles.c)
    target_include_directories(rr95_fork_profile_tests PRIVATE "${RR95_GAME_DIR}")
    if(RR95_ARCH STREQUAL "x86")
        target_sources(rr95_fork_profile_tests PRIVATE
            src/compat/fork_profiles_i686.S src/compat/fork_profiles_layout.c)
    endif()
    set_tests_properties(fork_profiles PROPERTIES TIMEOUT 120)
    rr95_add_unit_test(rr95_object_pool_tests NAME object_pool
        SOURCES tests/object_pool.c "${RR95_GAME_DIR}/OBJLIST.C")
    target_include_directories(rr95_object_pool_tests PRIVATE "${RR95_GAME_DIR}")
    rr95_add_unit_test(rr95_codec_tests NAME codec GAME_OBJECTS
        SOURCES tests/codec.c "${RR95_GAME_DIR}/DECOMPRESS.C"
            "${RR95_GAME_DIR}/HUFFMAN.C" "${RR95_GAME_DIR}/IMPLODE.C")
    set_source_files_properties(tests/codec.c PROPERTIES COMPILE_OPTIONS -Werror)
    set_tests_properties(codec PROPERTIES TIMEOUT 120)
    rr95_add_unit_test(rr95_archive_tests NAME archive GAME_OBJECTS
        SOURCES tests/archive.c src/compat/archive_native.c
            "${RR95_GAME_DIR}/DECOMPRESS.C"
            "${RR95_GAME_DIR}/HUFFMAN.C" "${RR95_GAME_DIR}/IMPLODE.C")
    set_source_files_properties(tests/archive.c src/compat/archive_native.c PROPERTIES COMPILE_OPTIONS -Werror)
    set_tests_properties(archive PROPERTIES TIMEOUT 120)
    rr95_add_unit_test(rr95_asset_table_tests NAME course_assets GAME_OBJECTS
        SOURCES tests/course_assets.c "${RR95_GAME_DIR}/COURSE.C" "${RR95_GAME_DIR}/COURSETABLES.C"
            "${RR95_GAME_DIR}/common/ROADBUCKETCOMMON.C")
    if(RR95_ARCH STREQUAL "x64")
        target_sources(rr95_asset_table_tests PRIVATE src/compat/course_assets_native.c)
    endif()
    set_source_files_properties(tests/course_assets.c PROPERTIES COMPILE_OPTIONS -Werror)
    rr95_add_unit_test(rr95_entity_runtime_tests NAME entity_runtime GAME_OBJECTS
        SOURCES tests/entity_runtime.c ${RR95_ENTITY_RUNTIME_TEST_SOURCES} "${RR95_GAME_DIR}/OBJLIST.C"
        OPTIONS "SHELL:-include \"${PROJECT_SOURCE_DIR}/tests/entity_runtime_declarations.h\"")
    target_link_options(rr95_entity_runtime_tests PRIVATE -Wl,--gc-sections)
    set_source_files_properties(tests/entity_runtime.c PROPERTIES COMPILE_OPTIONS -Werror)
    rr95_add_unit_test(rr95_pool_tests NAME pool
        SOURCES tests/pool.c src/compat/pool_native.c)
    rr95_add_unit_test(rr95_maf_tree_tests NAME maf_tree
        SOURCES tests/maf_tree.c src/compat/maf_tree_native.c)
    rr95_add_unit_test(rr95_maf_family_tests NAME maf_family GAME_OBJECTS
        SOURCES tests/maf_family.c src/compat/maf_family_native.c src/compat/maf_tree_native.c
            ${RR95_SPRITE_NATIVE_SOURCES})
    target_link_options(rr95_maf_family_tests PRIVATE -Wl,--gc-sections)
    rr95_add_unit_test(rr95_maf_runtime_tests NAME maf_runtime GAME_OBJECTS
        SOURCES tests/maf_runtime.c "${RR95_GAME_DIR}/MAF.C" src/compat/archive_native.c
            "${RR95_GAME_DIR}/DECOMPRESS.C" "${RR95_GAME_DIR}/HUFFMAN.C" "${RR95_GAME_DIR}/IMPLODE.C")
    if(RR95_ARCH STREQUAL "x64")
        target_sources(rr95_maf_runtime_tests PRIVATE
            src/compat/maf_runtime_native.c src/compat/maf_family_native.c src/compat/maf_tree_native.c
            ${RR95_SPRITE_NATIVE_SOURCES})
        target_link_options(rr95_maf_runtime_tests PRIVATE -Wl,--gc-sections -Wl,--wrap=malloc -Wl,--wrap=free
            -Wl,--wrap=rr95_archive_read_family -Wl,--wrap=rr95_archive_family_sizes)
    endif()
    set_source_files_properties(tests/maf_runtime.c src/compat/maf_runtime_native.c PROPERTIES COMPILE_OPTIONS -Werror)
    set_tests_properties(maf_runtime PROPERTIES TIMEOUT 30)
    rr95_add_unit_test(rr95_pglc_runtime_tests NAME pglc_runtime GAME_OBJECTS
        SOURCES tests/pglc_runtime.c ${RR95_PGLC_RUNTIME_TEST_SOURCES})
    target_link_options(rr95_pglc_runtime_tests PRIVATE -Wl,--gc-sections)
    if(RR95_ARCH STREQUAL "x64")
        target_sources(rr95_pglc_runtime_tests PRIVATE ${RR95_SPRITE_NATIVE_SOURCES}
            src/compat/sprite_sheet_native.c src/compat/maf_family_native.c src/compat/maf_tree_native.c)
        target_link_options(rr95_pglc_runtime_tests PRIVATE -Wl,--wrap=malloc -Wl,--wrap=calloc -Wl,--wrap=free)
    endif()
    set_source_files_properties(tests/pglc_runtime.c ${RR95_SPRITE_NATIVE_SOURCES} PROPERTIES COMPILE_OPTIONS -Werror)
    set_tests_properties(pglc_runtime PROPERTIES TIMEOUT 30)
    rr95_add_unit_test(rr95_cel_runtime_tests NAME cel_runtime GAME_OBJECTS
        SOURCES tests/cel_runtime.c ${RR95_CEL_RUNTIME_TEST_SOURCES}
            "${RR95_GAME_DIR}/COURSE.C" "${RR95_GAME_DIR}/COURSETABLES.C" "${RR95_GAME_DIR}/common/ROADBUCKETCOMMON.C"
            src/compat/archive_native.c "${RR95_GAME_DIR}/DECOMPRESS.C"
            "${RR95_GAME_DIR}/HUFFMAN.C" "${RR95_GAME_DIR}/IMPLODE.C"
        OPTIONS "SHELL:-include \"${PROJECT_SOURCE_DIR}/tests/cel_runtime_declarations.h\"")
    target_link_options(rr95_cel_runtime_tests PRIVATE -Wl,--gc-sections)
    if(RR95_ARCH STREQUAL "x64")
        target_sources(rr95_cel_runtime_tests PRIVATE src/compat/course_assets_native.c src/compat/animation_archive_native.c
            ${RR95_ANIMATION_NATIVE_SOURCES} ${RR95_CEL_NATIVE_SOURCES})
        target_link_options(rr95_cel_runtime_tests PRIVATE
            -Wl,--wrap=LoadPreparedArchive -Wl,--wrap=malloc -Wl,--wrap=calloc -Wl,--wrap=free)
    endif()
    set_source_files_properties(tests/cel_runtime.c PROPERTIES COMPILE_OPTIONS -Werror)
    set_tests_properties(cel_runtime PROPERTIES TIMEOUT 30)
    rr95_add_unit_test(rr95_animation_runtime_tests NAME animation_runtime GAME_OBJECTS
        SOURCES tests/animation_runtime.c ${RR95_ANIMATION_RUNTIME_TEST_SOURCES}
            ${RR95_GAME_DIR}/ANIMLOOK.C ${RR95_GAME_DIR}/common/HUDCOMMON.C
            ${RR95_GAME_DIR}/common/CARANIMCOMMON.C src/compat/archive_native.c src/compat/texture_spans.c
        LIBRARIES rr95_port_core)
    target_link_options(rr95_animation_runtime_tests PRIVATE -Wl,--gc-sections)
    set_source_files_properties(tests/animation_runtime.c PROPERTIES COMPILE_OPTIONS -Werror)
    if(RR95_ARCH STREQUAL "x64")
        target_sources(rr95_animation_runtime_tests PRIVATE src/compat/animation_archive_native.c
            src/compat/traffic_art_native.c src/compat/scene_art_native.c
            src/compat/maf_family_native.c src/compat/maf_tree_native.c ${RR95_SPRITE_NATIVE_SOURCES})
    endif()

    rr95_add_unit_test(rr95_course_tree_tests NAME course_tree
        SOURCES tests/course_tree.c src/compat/course_tree_native.c)
    target_link_options(rr95_course_tree_tests PRIVATE -Wl,--wrap=calloc)
    rr95_add_unit_test(rr95_course_runtime_tests NAME course_runtime GAME_OBJECTS
        SOURCES tests/course_runtime.c src/compat/course_runtime_native.c src/compat/course_tree_native.c
            ${RR95_COURSE_RUNTIME_TEST_SOURCES})
    if(RR95_ARCH STREQUAL "x64")
        target_sources(rr95_course_runtime_tests PRIVATE src/compat/course_assets_native.c src/compat/animation_archive_native.c
            ${RR95_ANIMATION_NATIVE_SOURCES} ${RR95_CEL_NATIVE_SOURCES})
    endif()
    target_link_options(rr95_course_runtime_tests PRIVATE -Wl,--gc-sections -Wl,--wrap=calloc -Wl,--wrap=free)
    set_source_files_properties(tests/course_runtime.c src/compat/course_runtime_native.c
        PROPERTIES COMPILE_OPTIONS -Werror)
    rr95_add_unit_test(rr95_track_runtime_tests NAME track_runtime GAME_OBJECTS
        SOURCES tests/track_runtime.c src/compat/track_runtime_native.c
            "${RR95_GAME_DIR}/TILESTATE.C" "${RR95_GAME_DIR}/OBJLIST.C"
            "${RR95_GAME_DIR}/common/SEGRINGCOMMON.C" "${RR95_GAME_DIR}/common/REJOINEDGECOMMON.C"
            "${RR95_GAME_DIR}/common/TILEBUILDCOMMON.C" "${RR95_GAME_DIR}/common/TILEBUILDCOMMON2.C"
            "${RR95_GAME_DIR}/common/TILEBUILDCOMMON3.C" "${RR95_GAME_DIR}/bss/TRACKGRAPHBSS.CPP")
    if(RR95_ARCH STREQUAL "x64")
        target_sources(rr95_track_runtime_tests PRIVATE src/compat/fork_profiles.c)
    else()
        target_sources(rr95_track_runtime_tests PRIVATE src/compat/fork_profiles_i686.S)
    endif()
    set_source_files_properties(tests/track_runtime.c src/compat/track_runtime_native.c
        PROPERTIES COMPILE_OPTIONS -Werror)
    target_link_options(rr95_track_runtime_tests PRIVATE -Wl,--wrap=calloc)
    set_tests_properties(track_runtime PROPERTIES TIMEOUT 30)
    set_source_files_properties(tests/maf_family.c src/compat/maf_family_native.c
        PROPERTIES COMPILE_OPTIONS -Werror)

    rr95_add_unit_test(rr95_sdl_link_test NAME sdl3_runtime SOURCES tests/sdl_link.c
        LIBRARIES rr95_api SDL3::SDL3 OPTIONS -Wall -Wextra -Wpedantic -Werror)

    if(RR95_ARCH STREQUAL "x86")
        rr95_add_unit_test(rr95_compiler_behavior NAME compiler_behavior GAME_OBJECTS
            SOURCES tests/compiler_behavior.c tests/x86_reference.S ${RR95_BEHAVIOR_C_SOURCES} ${RR95_BEHAVIOR_COMPAT_SOURCES}
            LIBRARIES rr95_port_core)
        add_dependencies(rr95_compiler_behavior rr95_port_overrides rr95_full_compiler_checks)
        target_link_options(rr95_compiler_behavior PRIVATE -Wl,--gc-sections)
        set_tests_properties(compiler_behavior PROPERTIES TIMEOUT 120)
    endif()

    rr95_add_unit_test(rr95_jpeg_compat NAME jpeg_compat GAME_OBJECTS
        SOURCES tests/jpeg_compat.c ${RR95_JPEG_LIBRARY_C_SOURCES})
    target_compile_definitions(rr95_jpeg_compat PRIVATE RR95_JPEG_ABI=1)
    set_source_files_properties(tests/jpeg_compat.c PROPERTIES COMPILE_OPTIONS -Werror)
    set_tests_properties(jpeg_compat PROPERTIES TIMEOUT 120)

    add_library(rr95_jpeg_objects OBJECT EXCLUDE_FROM_ALL ${RR95_JPEG_LIBRARY_C_SOURCES})
    rr95_configure_game_objects(rr95_jpeg_objects)

    set(screen_runtime_sources ${RR95_SCREEN_RUNTIME_TEST_SOURCES})
    if(RR95_ARCH STREQUAL "x64")
        set(screen_runtime_sources src/compat/screen_images_native.c)
    endif()
    rr95_add_unit_test(rr95_screen_runtime_tests NAME screen_runtime GAME_OBJECTS
        SOURCES tests/screen_runtime.c ${screen_runtime_sources} ${RR95_GAME_DIR}/bss/SURFLOCKBSS.CPP
            $<TARGET_OBJECTS:rr95_jpeg_objects> LIBRARIES rr95_port_core)
    target_link_options(rr95_screen_runtime_tests PRIVATE -Wl,--gc-sections)
    if(RR95_ARCH STREQUAL "x64")
        target_link_options(rr95_screen_runtime_tests PRIVATE -Wl,--wrap=calloc -Wl,--wrap=free)
    endif()

    rr95_add_unit_test(rr95_race_records_tests NAME race_records GAME_OBJECTS
        SOURCES tests/race_records.c ${RR95_RACE_RECORDS_TEST_SOURCES}
            ${RR95_GAME_DIR}/common/OBJSCHEDCOMMON.C ${RR95_GAME_DIR}/common/OBJSCHEDCOMMON2.C
            ${RR95_GAME_DIR}/common/OBJSCHEDCOMMON3.C ${RR95_GAME_DIR}/common/OBJSCHEDCOMMON4.C
            ${RR95_GAME_DIR}/common/HUDCOMMON3.C ${RR95_GAME_DIR}/bss/OBJSCHEDBSS.CPP)
    target_link_options(rr95_race_records_tests PRIVATE -Wl,--gc-sections)
    if(RR95_ARCH STREQUAL "x64")
        target_sources(rr95_race_records_tests PRIVATE src/compat/racer_data_native.c)
    endif()
    set_source_files_properties(tests/screen_runtime.c tests/race_records.c src/compat/screen_images_native.c
        PROPERTIES COMPILE_OPTIONS -Werror)

    rr95_add_unit_test(rr95_network_runtime_tests NAME network_runtime GAME_OBJECTS
        SOURCES tests/network_runtime.c src/compat/lan_connect.c ${RR95_NETWORK_RUNTIME_TEST_SOURCES}
            ${RR95_GAME_DIR}/bss/NETLAYERBSS2.CPP
        LIBRARIES ws2_32)
    target_link_options(rr95_network_runtime_tests PRIVATE -Wl,--gc-sections -Wl,--wrap=malloc -Wl,--wrap=free)
    set_source_files_properties(tests/network_runtime.c PROPERTIES COMPILE_OPTIONS -Werror)

    rr95_add_unit_test(rr95_full_color_pictures_tests NAME full_color_pictures GAME_OBJECTS
        SOURCES tests/full_color_pictures.c src/features/full_color_pictures.c $<TARGET_OBJECTS:rr95_jpeg_objects>
        LIBRARIES rr95_port_core rr95_settings ARGS "${CMAKE_CURRENT_BINARY_DIR}/full-color-pictures")
    set_source_files_properties(tests/full_color_pictures.c PROPERTIES COMPILE_OPTIONS -Werror)

    # Resource-only text DLLs for deterministic locale tests, not game data.
    foreach(code ENU DEU FRA ITA ESP FIN BAD)
        set(fixture "#include <windows.h>\nSTRINGTABLE\nBEGIN\n")
        if(code STREQUAL "BAD")
            string(APPEND fixture "0 \"16 505\"\n")
        else()
            string(APPEND fixture "0 \"65536 505\"\n")
        endif()
        foreach(id RANGE 1 505)
            if(id EQUAL 366)
                string(APPEND fixture "${id} \"${code} saves:*.rrs=All files\\0*.*\\0\"\n")
            elseif(id EQUAL 143)
                string(APPEND fixture "${id} \"00:00\"\n")
            else()
                string(APPEND fixture "${id} \"${code} text ${id}\"\n")
            endif()
        endforeach()
        string(APPEND fixture "END\n")
        set(resource "${CMAKE_CURRENT_BINARY_DIR}/language-fixtures/${code}.rc")
        file(GENERATE OUTPUT "${resource}" CONTENT "${fixture}")
        if(RR95_POSIX)
            # No resource compiler here: write the same string table into a resource-only PE file.
            set(dll "${CMAKE_CURRENT_BINARY_DIR}/language-fixtures/TEXT/${code}.dll")
            add_custom_command(OUTPUT "${dll}"
                COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/scripts/pe_strings.py" "${resource}" "${dll}"
                DEPENDS "${resource}" "${PROJECT_SOURCE_DIR}/scripts/pe_strings.py" "${PROJECT_SOURCE_DIR}/scripts/rc_strings.py"
                VERBATIM)
            add_custom_target(rr95_language_fixture_${code} DEPENDS "${dll}")
        else()
            add_library(rr95_language_fixture_${code} SHARED "${resource}")
            set_target_properties(rr95_language_fixture_${code} PROPERTIES LINKER_LANGUAGE C PREFIX ""
                OUTPUT_NAME "${code}" RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/language-fixtures/TEXT")
        endif()
    endforeach()

    rr95_add_unit_test(rr95_language_tests NAME language GAME_OBJECTS
        SOURCES tests/language.c src/features/language.c src/features/units.c src/app/display_strings.c
            ${RR95_LANGUAGE_TEST_SOURCES}
        LIBRARIES rr95_settings user32 gdi32 OPTIONS -Werror -Wno-cast-function-type
        ARGS "${CMAKE_CURRENT_BINARY_DIR}/language-test" "${CMAKE_CURRENT_BINARY_DIR}/language-fixtures")
    target_link_options(rr95_language_tests PRIVATE -Wl,--wrap=malloc -Wl,--wrap=free)
    foreach(code ENU DEU FRA ITA ESP FIN BAD)
        add_dependencies(rr95_language_tests rr95_language_fixture_${code})
    endforeach()

    rr95_add_unit_test(rr95_unit_selection_tests NAME unit_selection
        SOURCES tests/units.c src/features/units.c src/app/display_strings.c
        LIBRARIES rr95_settings user32 gdi32 ARGS "${CMAKE_CURRENT_BINARY_DIR}/unit-selection.ini")

    rr95_add_unit_test(rr95_display_settings_tests NAME display_settings SOURCES tests/display_settings.c
        LIBRARIES rr95_settings ARGS "${CMAKE_CURRENT_BINARY_DIR}/display-settings.ini")

    rr95_add_unit_test(rr95_display_menu_tests NAME display_menu
        SOURCES tests/display_menu.c src/app/display_menu.c src/app/display_options.c src/app/display_strings.c
            src/features/options_shadow.c src/features/options_categories.c
        LIBRARIES rr95_settings user32 gdi32 ARGS "${CMAKE_CURRENT_BINARY_DIR}/display-menu.ini")
    target_include_directories(rr95_display_menu_tests PRIVATE "${RR95_GAME_DIR}")

    rr95_add_unit_test(rr95_options_shadow_tests NAME options_shadow
        SOURCES tests/options_shadow.c src/features/options_shadow.c
        LIBRARIES user32)
    target_include_directories(rr95_options_shadow_tests PRIVATE "${RR95_GAME_DIR}")

    rr95_add_unit_test(rr95_menu_help_shadow_tests NAME menu_help_shadow
        SOURCES tests/menu_help_shadow.c src/features/menu_help_shadow.c
        LIBRARIES user32)
    target_include_directories(rr95_menu_help_shadow_tests PRIVATE "${RR95_GAME_DIR}")

    rr95_add_unit_test(rr95_menu_runtime_tests NAME menu_runtime GAME_OBJECTS
        SOURCES tests/menu_runtime.c src/shim/shim_window.c src/app/display_menu.c src/app/display_options.c
            src/app/display_strings.c src/features/menu_navigation.c src/features/gamepad_glyphs.c
            src/features/cd_player_logic.c src/features/feature_files.c
            src/features/options_shadow.c src/features/options_categories.c src/features/build_info.c
            ${RR95_MENU_RUNTIME_TEST_SOURCES}
        LIBRARIES rr95_sdl3_backend rr95_settings SDL3::SDL3 user32 gdi32 OPTIONS -Wno-cast-function-type
        ARGS "${CMAKE_CURRENT_BINARY_DIR}/menu-runtime.ini")
    target_include_directories(rr95_menu_runtime_tests PRIVATE "${RR95_GENERATED_DIR}")
    add_dependencies(rr95_menu_runtime_tests rr95_build_info)
    set_source_files_properties(tests/menu_runtime.c PROPERTIES COMPILE_OPTIONS -Werror)
    set_source_files_properties(${RR95_MENU_RUNTIME_TEST_SOURCES} PROPERTIES
        COMPILE_OPTIONS "-include;${PROJECT_SOURCE_DIR}/tests/menu_runtime_globals.h")
    target_link_options(rr95_menu_runtime_tests PRIVATE -Wl,--gc-sections)

    rr95_add_unit_test(rr95_port_tests NAME port_units SOURCES tests/port_units.c
        LIBRARIES rr95_port_core rr95_settings ARGS "${CMAKE_CURRENT_BINARY_DIR}/port_units")
    if(RR95_PORTABLE_GDI OR RR95_POSIX)
        target_compile_definitions(rr95_port_tests PRIVATE RR95_PORTABLE_GDI)
    endif()
    rr95_add_unit_test(rr95_wide_layout_tests NAME wide_layout SOURCES tests/wide_layout.c LIBRARIES rr95_port_core)
    rr95_add_unit_test(rr95_full_color_sky_tests NAME full_color_sky
        SOURCES tests/full_color_sky.c src/features/full_color_sky.c src/features/sky_gradient.c LIBRARIES rr95_port_core)
    rr95_add_unit_test(rr95_full_color_twin_tests NAME full_color_twin SOURCES tests/full_color_twin.c
        LIBRARIES rr95_port_core OPTIONS -Wall -Wextra -Wpedantic -Werror)
    rr95_add_unit_test(rr95_race_picture_tests NAME race_picture SOURCES tests/race_picture.c src/features/race_picture.c
        LIBRARIES rr95_settings ARGS "${CMAKE_CURRENT_BINARY_DIR}/race-picture.ini")
    rr95_add_unit_test(rr95_bike_shadows_tests NAME bike_shadows SOURCES tests/bike_shadows.c src/features/bike_shadows.c
        LIBRARIES rr95_settings ARGS "${CMAKE_CURRENT_BINARY_DIR}/bike-shadows.ini")
    rr95_add_unit_test(rr95_distance_haze_tests NAME distance_haze SOURCES tests/distance_haze.c src/features/distance_haze.c
        LIBRARIES rr95_settings rr95_port_core ARGS "${CMAKE_CURRENT_BINARY_DIR}/distance-haze.ini")
    rr95_add_unit_test(rr95_detail_art_tests NAME detail_art SOURCES tests/detail_art.c LIBRARIES rr95_port_core)
    rr95_add_unit_test(rr95_full_color_picture_tests NAME full_color_picture SOURCES tests/full_color_picture.c
        LIBRARIES rr95_port_core)
    rr95_add_unit_test(rr95_side_blur_tests NAME side_blur SOURCES tests/side_blur.c LIBRARIES rr95_port_core)
    rr95_add_unit_test(rr95_window_place_tests NAME window_place SOURCES tests/window_place.c LIBRARIES rr95_port_core)

    rr95_add_unit_test(rr95_window_memory_tests NAME window_memory SOURCES tests/window_memory.c src/app/window_memory.c
        LIBRARIES rr95_settings ARGS "${CMAKE_CURRENT_BINARY_DIR}/window-memory.ini")
    target_link_options(rr95_window_memory_tests PRIVATE -Wl,--wrap=rr_settings_close -Wl,--wrap=rr_settings_open_key)

    rr95_add_unit_test(rr95_game_folder_tests NAME game_folder SOURCES tests/game_folder_units.c
        LIBRARIES rr95_port_core rr95_settings ARGS "${CMAKE_CURRENT_BINARY_DIR}/game_folder")
    rr95_add_unit_test(rr95_pad_tests NAME pad_units SOURCES tests/pad_units.c LIBRARIES rr95_port_core)
    rr95_add_unit_test(rr95_input_source_tests NAME input_source SOURCES tests/input_source.c LIBRARIES rr95_port_core)

    rr95_add_unit_test(rr95_gamepad_glyphs_tests NAME gamepad_glyphs
        SOURCES tests/gamepad_glyphs.c src/features/gamepad_glyphs.c src/features/cd_player_logic.c
            src/features/feature_files.c src/app/display_strings.c
        LIBRARIES rr95_port_core rr95_settings SDL3::SDL3 user32 gdi32
        OPTIONS -Wall -Wextra -Werror -Wno-cast-function-type ARGS "${CMAKE_CURRENT_BINARY_DIR}/modern-input.ini")
    target_compile_definitions(rr95_gamepad_glyphs_tests PRIVATE RR95_TEST_ASSET_ROOT="${PROJECT_SOURCE_DIR}/assets/")
    target_include_directories(rr95_gamepad_glyphs_tests PRIVATE "${RR95_GAME_DIR}")

    rr95_add_unit_test(rr95_audio_tests NAME audio_units SOURCES tests/audio_units.c LIBRARIES rr95_port_core)
    rr95_add_unit_test(rr95_video_tests NAME video_units SOURCES tests/video_units.c LIBRARIES rr95_port_core)
    rr95_add_unit_test(rr95_midi_runtime_tests NAME midi_runtime GAME_OBJECTS
        SOURCES tests/midi_runtime.c ${RR95_MIDI_RUNTIME_TEST_SOURCES} LIBRARIES rr95_api winmm)
    if(RR95_ARCH STREQUAL "x64")
        target_sources(rr95_midi_runtime_tests PRIVATE src/compat/mids_native.c)
    endif()
    rr95_add_unit_test(rr95_video_runtime_tests NAME video_runtime GAME_OBJECTS
        SOURCES tests/video_runtime.c ${RR95_VIDEO_RUNTIME_TEST_SOURCES} LIBRARIES rr95_api winmm)
    target_link_options(rr95_midi_runtime_tests PRIVATE -Wl,--gc-sections)
    target_link_options(rr95_video_runtime_tests PRIVATE -Wl,--gc-sections)
    set_source_files_properties(tests/midi_runtime.c tests/video_runtime.c src/compat/mids_native.c
        PROPERTIES COMPILE_OPTIONS -Werror)
    rr95_add_unit_test(rr95_anniversary_video_tests NAME anniversary_videos
        SOURCES tests/anniversary_videos.c src/features/anniversary_videos.c src/features/showroom_videos.c
        LIBRARIES rr95_settings user32 ARGS "${CMAKE_CURRENT_BINARY_DIR}/anniversary-videos")

    rr95_add_unit_test(rr95_skip_intro_tests NAME skip_intro_credits GAME_OBJECTS
        SOURCES tests/skip_intro_credits.c src/features/skip_intro_credits.c ${RR95_SKIP_INTRO_TEST_SOURCES}
        LIBRARIES rr95_settings user32 gdi32 ARGS "${CMAKE_CURRENT_BINARY_DIR}/skip-intro.ini")
    set_source_files_properties(tests/skip_intro_credits.c src/features/skip_intro_credits.c PROPERTIES COMPILE_OPTIONS -Werror)
    target_link_options(rr95_skip_intro_tests PRIVATE -Wl,--gc-sections)

    rr95_add_unit_test(rr95_klub_grudge_tests NAME klub_grudge GAME_OBJECTS
        SOURCES tests/klub_grudge.c src/features/klub_grudge.c ${RR95_KLUB_GRUDGE_TEST_SOURCES}
        LIBRARIES rr95_settings user32 gdi32 ARGS "${CMAKE_CURRENT_BINARY_DIR}/klub-grudge.ini")
    set_source_files_properties(tests/klub_grudge.c src/features/klub_grudge.c PROPERTIES COMPILE_OPTIONS -Werror)
    target_link_options(rr95_klub_grudge_tests PRIVATE -Wl,--gc-sections)

    rr95_add_unit_test(rr95_grudges_tests NAME grudges GAME_OBJECTS
        SOURCES tests/grudges.c src/features/grudges.c src/features/klub_grudge.c ${RR95_KLUB_GRUDGE_TEST_SOURCES}
        LIBRARIES rr95_settings user32 gdi32 ARGS "${CMAKE_CURRENT_BINARY_DIR}/grudges.ini")
    set_source_files_properties(tests/grudges.c src/features/grudges.c PROPERTIES COMPILE_OPTIONS -Werror)
    target_link_options(rr95_grudges_tests PRIVATE -Wl,--gc-sections)
    if(RR95_ARCH STREQUAL "x64")
        target_sources(rr95_klub_grudge_tests PRIVATE src/compat/racer_data_native.c)
        target_sources(rr95_grudges_tests PRIVATE src/compat/racer_data_native.c)
    endif()

    rr95_add_unit_test(rr95_lean_fix_tests NAME lean_fix GAME_OBJECTS
        SOURCES tests/lean_fix.c src/features/lean_fix.c ${RR95_LEAN_FIX_TEST_SOURCES}
        LIBRARIES rr95_settings user32 gdi32 ARGS "${CMAKE_CURRENT_BINARY_DIR}/lean-fix.ini")
    set_source_files_properties(tests/lean_fix.c src/features/lean_fix.c PROPERTIES COMPILE_OPTIONS -Werror)
    target_link_options(rr95_lean_fix_tests PRIVATE -Wl,--gc-sections)

    if(RR95_ARCH STREQUAL "x86")
        rr95_add_unit_test(rr95_race_detail_tests NAME race_detail GAME_OBJECTS
            SOURCES tests/race_detail.c src/features/race_resolution.c src/features/race_detail.c ${RR95_RACE_DETAIL_TEST_SOURCES}
            LIBRARIES rr95_settings ARGS "${CMAKE_CURRENT_BINARY_DIR}/race-detail.ini")
        set_source_files_properties(tests/race_detail.c PROPERTIES COMPILE_OPTIONS -Werror)
        target_link_options(rr95_race_detail_tests PRIVATE -Wl,--gc-sections)
    endif()

    rr95_add_unit_test(rr95_draw_distance_tests NAME draw_distance GAME_OBJECTS
        SOURCES tests/draw_distance.c src/features/draw_distance.c ${RR95_DRAW_DISTANCE_TEST_SOURCES}
            src/compat/maf_family_native.c src/compat/maf_tree_native.c ${RR95_SPRITE_NATIVE_SOURCES}
        LIBRARIES rr95_settings ARGS "${CMAKE_CURRENT_BINARY_DIR}/draw-distance.ini")
    set_source_files_properties(tests/draw_distance.c PROPERTIES COMPILE_OPTIONS -Werror)
    target_link_options(rr95_draw_distance_tests PRIVATE -Wl,--gc-sections -Wl,--wrap=rr_settings_flush)

    rr95_add_unit_test(rr95_fork_cop_fix_tests NAME fork_cop_fix GAME_OBJECTS
        SOURCES tests/fork_cop_fix.c src/features/fork_cop_fix.c ${RR95_FORK_COP_FIX_TEST_SOURCES}
        LIBRARIES rr95_settings user32 gdi32 ARGS "${CMAKE_CURRENT_BINARY_DIR}/fork-cop-fix.ini")
    set_source_files_properties(tests/fork_cop_fix.c src/features/fork_cop_fix.c PROPERTIES COMPILE_OPTIONS -Werror)
    target_link_options(rr95_fork_cop_fix_tests PRIVATE -Wl,--gc-sections)
    if(RR95_ARCH STREQUAL "x64")
        target_sources(rr95_fork_cop_fix_tests PRIVATE src/compat/racer_data_native.c)
    endif()

    if(RR95_ARCH STREQUAL "x86")
        rr95_add_unit_test(rr95_city_pedestrian_fix_tests NAME city_pedestrian_fix GAME_OBJECTS
            SOURCES tests/city_pedestrian_fix.c src/features/city_pedestrian_fix.c ${RR95_CITY_PEDESTRIAN_FIX_TEST_SOURCES}
            LIBRARIES rr95_settings ARGS "${CMAKE_CURRENT_BINARY_DIR}/city-pedestrian-fix.ini")
        set_source_files_properties(tests/city_pedestrian_fix.c PROPERTIES COMPILE_OPTIONS -Werror)
        target_link_options(rr95_city_pedestrian_fix_tests PRIVATE -Wl,--gc-sections)
    endif()

    rr95_add_unit_test(rr95_punch_shadow_fix_tests NAME punch_shadow_fix
        SOURCES tests/punch_shadow_fix.c src/features/punch_shadow_fix.c
        LIBRARIES rr95_settings ARGS "${CMAKE_CURRENT_BINARY_DIR}/punch-shadow-fix.ini")
    rr95_add_unit_test(rr95_odometer_tests NAME odometer
        SOURCES tests/odometer.c src/features/odometer.c
        LIBRARIES rr95_settings ARGS "${CMAKE_CURRENT_BINARY_DIR}/odometer.ini")
    rr95_add_unit_test(rr95_building_end_faces_tests NAME building_end_faces GAME_OBJECTS
        SOURCES tests/building_end_faces.c src/features/building_end_faces.c
        LIBRARIES rr95_settings ARGS "${CMAKE_CURRENT_BINARY_DIR}/building-end-faces.ini")
    set_source_files_properties(tests/building_end_faces.c src/features/building_end_faces.c
        PROPERTIES COMPILE_OPTIONS -Werror)
    if(RR95_ARCH STREQUAL "x86")
        rr95_add_unit_test(rr95_far_texture_colors_tests NAME far_texture_colors GAME_OBJECTS
            SOURCES tests/far_texture_colors.c src/features/far_texture_colors.c src/features/far_texture_colors_race.c
            LIBRARIES rr95_settings ARGS "${CMAKE_CURRENT_BINARY_DIR}/far-texture-colors-test")
    endif()
    set_source_files_properties(tests/far_texture_colors.c src/features/far_texture_colors.c
        src/features/far_texture_colors_race.c PROPERTIES COMPILE_OPTIONS -Werror)
    if(RR95_ARCH STREQUAL "x64")
        rr95_add_unit_test(rr95_far_texture_maf_tests NAME far_texture_maf GAME_OBJECTS
            SOURCES tests/far_texture_maf.c src/features/far_texture_colors.c src/features/far_texture_colors_race.c
                src/compat/maf_family_native.c src/compat/maf_tree_native.c ${RR95_SPRITE_NATIVE_SOURCES}
            LIBRARIES rr95_settings ARGS "${CMAKE_CURRENT_BINARY_DIR}/far-texture-maf")
        set_source_files_properties(tests/far_texture_maf.c PROPERTIES COMPILE_OPTIONS -Werror)
        target_link_options(rr95_far_texture_maf_tests PRIVATE -Wl,--gc-sections)
    endif()
    rr95_add_unit_test(rr95_course_map_tests NAME course_map GAME_OBJECTS
        SOURCES tests/course_map.c src/features/course_map.c
        LIBRARIES rr95_port_core rr95_settings ARGS "${CMAKE_CURRENT_BINARY_DIR}/course-map.ini")
    set_source_files_properties(tests/course_map.c src/features/course_map.c PROPERTIES COMPILE_OPTIONS -Werror)

    rr95_add_unit_test(rr95_bike_menu_order_tests NAME bike_menu_order GAME_OBJECTS
        SOURCES tests/bike_menu_order.c src/features/bike_menu_order.c ${RR95_BIKE_MENU_ORDER_TEST_SOURCES}
        LIBRARIES rr95_settings user32 gdi32 ARGS "${CMAKE_CURRENT_BINARY_DIR}/bike-menu-order.ini")
    set_source_files_properties(tests/bike_menu_order.c src/features/bike_menu_order.c PROPERTIES COMPILE_OPTIONS -Werror)
    set_source_files_properties(${RR95_BIKE_MENU_ORDER_TEST_SOURCES} PROPERTIES
        COMPILE_OPTIONS "-include;${PROJECT_SOURCE_DIR}/tests/menu_runtime_globals.h")
    target_link_options(rr95_bike_menu_order_tests PRIVATE -Wl,--gc-sections)

    rr95_add_unit_test(rr95_native120_tests NAME native_120hz GAME_OBJECTS
        SOURCES tests/native_120hz.c src/features/native_120hz.c src/features/lean_fix.c src/features/race_detail.c ${RR95_NATIVE_TIMING_TEST_SOURCES}
        LIBRARIES rr95_api rr95_settings user32 gdi32 winmm
        OPTIONS -Wno-cast-function-type "SHELL:-include \"${PROJECT_SOURCE_DIR}/tests/ps1_controls_declarations.h\"")
    if(RR95_ARCH STREQUAL "x64")
        target_sources(rr95_native120_tests PRIVATE src/compat/scene_art_native.c)
    endif()
    target_link_options(rr95_native120_tests PRIVATE -Wl,--gc-sections)

    rr95_add_unit_test(rr95_frame_limit_tests NAME frame_limit SOURCES tests/frame_limit.c src/features/frame_limit.c
        LIBRARIES rr95_settings ARGS "${CMAKE_CURRENT_BINARY_DIR}/frame-limit.ini")
    target_link_options(rr95_frame_limit_tests PRIVATE -Wl,--wrap=rr_settings_flush)

    rr95_add_unit_test(rr95_save_slots_tests NAME save_slots SOURCES tests/save_slots.c src/features/save_slots.c
        OPTIONS -Wall -Wextra -Werror -Wno-format-truncation ARGS "${CMAKE_CURRENT_BINARY_DIR}/save_slots"
        "${RR95_GAME_DIR}")
    rr95_add_unit_test(rr95_save_runtime_tests NAME save_runtime GAME_OBJECTS
        SOURCES tests/save_runtime.c src/features/save_slots.c ${RR95_SAVE_RUNTIME_TEST_SOURCES}
            ${RR95_GAME_DIR}/common/BIKEMOVECOMMON.C ${RR95_GAME_DIR}/common/FRAMEPUBLISHCOMMON.C
            ${RR95_GAME_DIR}/bss/SAVELOADBSS.CPP)
    if(RR95_ARCH STREQUAL "x64")
        target_sources(rr95_save_runtime_tests PRIVATE src/compat/racer_data_native.c)
    else()
        target_sources(rr95_save_runtime_tests PRIVATE ${RR95_GAME_DIR}/common/RANDTRACKCOMMON.C
            ${RR95_GAME_DIR}/common/TEXVIEWCOMMON.C)
    endif()
    target_link_options(rr95_save_runtime_tests PRIVATE -Wl,--gc-sections)
    set_source_files_properties(tests/save_runtime.c PROPERTIES COMPILE_OPTIONS -Werror)

    rr95_add_unit_test(rr95_ps1_controls_tests NAME ps1_controls GAME_OBJECTS
        SOURCES tests/ps1_controls.c src/features/ps1_controls.c src/app/display_strings.c src/shim/pad_map.c
            ${RR95_PLAYSTATION_CONTROLS_TEST_SOURCES}
        LIBRARIES rr95_settings rr95_port_core user32 gdi32 winmm
        OPTIONS "SHELL:-include \"${PROJECT_SOURCE_DIR}/tests/ps1_controls_declarations.h\""
        ARGS "${CMAKE_CURRENT_BINARY_DIR}/ps1-controls.ini")
    set_source_files_properties(tests/ps1_controls.c src/features/ps1_controls.c PROPERTIES COMPILE_OPTIONS -Werror)
    target_link_options(rr95_ps1_controls_tests PRIVATE -Wl,--gc-sections)

    rr95_add_unit_test(rr95_vibration_tests NAME vibration GAME_OBJECTS
        SOURCES tests/vibration.c src/features/vibration.c src/app/display_strings.c
            ${RR95_VIBRATION_INPUT_TEST_SOURCES}
        LIBRARIES rr95_settings rr95_port_core user32 gdi32 OPTIONS -Werror -Wno-cast-function-type
        ARGS "${CMAKE_CURRENT_BINARY_DIR}/vibration.ini")
    target_link_options(rr95_vibration_tests PRIVATE -Wl,--gc-sections -Wl,--wrap=rr_settings_flush)

    rr95_add_unit_test(rr95_taunt_tests NAME taunt GAME_OBJECTS
        SOURCES tests/taunt.c src/features/taunt.c src/app/display_strings.c src/shim/pad_map.c src/shim/input_source.c
            ${RR95_TAUNT_TEST_SOURCES}
        LIBRARIES rr95_settings user32 gdi32 ARGS "${CMAKE_CURRENT_BINARY_DIR}/taunt.ini")
    set_source_files_properties(tests/taunt.c src/features/taunt.c PROPERTIES COMPILE_OPTIONS "-Werror;-Wno-cast-function-type")
    target_link_options(rr95_taunt_tests PRIVATE -Wl,--gc-sections -Wl,--wrap=rr_settings_flush)

    rr95_add_unit_test(rr95_vibration_sdl_tests NAME vibration_sdl
        SOURCES tests/vibration_sdl.c LIBRARIES rr95_sdl3_backend SDL3::SDL3)
    target_link_options(rr95_vibration_sdl_tests PRIVATE -Wl,--wrap=SDL_GetGamepads)

    rr95_add_unit_test(rr95_race_pause_tests NAME race_pause GAME_OBJECTS
        SOURCES tests/race_pause_controls.c src/features/race_pause_controls.c src/compat/pad_controls.c
            src/compat/race_close.c ${RR95_RACE_PAUSE_TEST_SOURCES}
        LIBRARIES rr95_settings rr95_port_core user32 gdi32 winmm ARGS "${CMAKE_CURRENT_BINARY_DIR}/race-pause.ini")
    target_link_options(rr95_race_pause_tests PRIVATE -Wl,--gc-sections)
    set_source_files_properties(tests/race_pause_controls.c src/features/race_pause_controls.c PROPERTIES COMPILE_OPTIONS -Werror)

    rr95_add_unit_test(rr95_symmetric_steering_tests NAME symmetric_steering GAME_OBJECTS
        SOURCES tests/symmetric_steering.c src/features/symmetric_steering.c src/shim/pad_map.c
            ${RR95_SYMMETRIC_STEERING_TEST_SOURCES}
        LIBRARIES rr95_settings user32 gdi32 winmm ARGS "${CMAKE_CURRENT_BINARY_DIR}/symmetric-steering.ini")
    set_source_files_properties(tests/symmetric_steering.c src/features/symmetric_steering.c PROPERTIES COMPILE_OPTIONS -Werror)
    target_include_directories(rr95_symmetric_steering_tests PRIVATE "${PROJECT_SOURCE_DIR}/include")
    target_link_options(rr95_symmetric_steering_tests PRIVATE -Wl,--gc-sections)

    rr95_add_unit_test(rr95_restroom_pictures_tests NAME restroom_pictures GAME_OBJECTS
        SOURCES tests/restroom_pictures.c src/features/restroom_pictures.c ${RR95_RESTROOM_PICTURES_TEST_SOURCES}
        LIBRARIES rr95_settings rr95_port_core user32 gdi32 winmm ARGS "${CMAKE_CURRENT_BINARY_DIR}/restroom-pictures")
    set_source_files_properties(tests/restroom_pictures.c src/features/restroom_pictures.c PROPERTIES COMPILE_OPTIONS -Werror)
    target_include_directories(rr95_restroom_pictures_tests PRIVATE "${PROJECT_SOURCE_DIR}/include")
    target_link_options(rr95_restroom_pictures_tests PRIVATE -Wl,--gc-sections)

    rr95_add_unit_test(rr95_sound_mix_tests NAME sound_mix GAME_OBJECTS
        SOURCES tests/sound_mix.c src/features/sound_mix.c ${RR95_SOUND_MIX_TEST_SOURCES}
        LIBRARIES rr95_settings user32 gdi32 winmm ARGS "${CMAKE_CURRENT_BINARY_DIR}/sound-mix.ini")
    set_source_files_properties(tests/sound_mix.c src/features/sound_mix.c PROPERTIES COMPILE_OPTIONS -Werror)
    target_link_options(rr95_sound_mix_tests PRIVATE -Wl,--gc-sections)

    rr95_add_unit_test(rr95_menu_navigation_tests NAME menu_navigation
        SOURCES tests/menu_navigation.c src/features/menu_navigation.c
        LIBRARIES rr95_settings ARGS "${CMAKE_CURRENT_BINARY_DIR}/menu-navigation.ini")
    target_include_directories(rr95_menu_navigation_tests PRIVATE "${RR95_GAME_DIR}")

    rr95_add_unit_test(rr95_panel_input_tests NAME panel_input
        SOURCES tests/panel_input.c src/features/panel_input.c src/features/menu_navigation.c
        LIBRARIES rr95_settings ARGS "${CMAKE_CURRENT_BINARY_DIR}/panel-input.ini")
    target_include_directories(rr95_panel_input_tests PRIVATE "${RR95_GAME_DIR}")

    rr95_add_unit_test(rr95_background_audio_tests NAME background_audio
        SOURCES tests/background_audio.c src/features/background_audio.c src/features/fast_midi_changes.c src/shim/shim_midi.c src/shim/shim_window.c
        LIBRARIES rr95_port_core rr95_settings SDL3::SDL3 OPTIONS -Wall -Wextra -Werror -Wno-cast-function-type
        ARGS "${CMAKE_CURRENT_BINARY_DIR}/background-audio.ini")
    target_link_options(rr95_background_audio_tests PRIVATE -Wl,--gc-sections)
    if(RR95_POSIX)
        rr95_add_unit_test(rr95_midi_synth_tests NAME midi_synth SOURCES tests/midi_synth.c LIBRARIES winmm)
        if(TARGET rr95_soundfont)
            add_dependencies(rr95_midi_synth_tests rr95_soundfont)
            target_compile_definitions(rr95_midi_synth_tests PRIVATE RR95_FLUIDSYNTH)
            set_tests_properties(midi_synth PROPERTIES ENVIRONMENT "RR95_SOUNDFONT=;XDG_DATA_HOME=/dev/null")
            add_test(NAME midi_bundled_bank COMMAND rr95_midi_synth_tests)
            set_tests_properties(midi_bundled_bank PROPERTIES ENVIRONMENT "RR95_SOUNDFONT=${bank_dir}/GM.sf2")
        endif()
    endif()

    rr95_add_unit_test(rr95_music_silence_tests NAME music_silence SOURCES tests/music_silence.c src/features/skip_music_silence.c
        LIBRARIES rr95_music_codecs rr95_settings ARGS "${CMAKE_CURRENT_BINARY_DIR}/music-silence-test.ini")
    rr95_add_unit_test(rr95_background_play_tests NAME background_play
        SOURCES tests/background_play.c src/features/background_play.c src/features/background_audio.c
        LIBRARIES rr95_settings ARGS "${CMAKE_CURRENT_BINARY_DIR}/background-play.ini")
    target_include_directories(rr95_background_play_tests PRIVATE "${RR95_GAME_DIR}")

    rr95_add_unit_test(rr95_rrm_tests NAME rrm_format SOURCES tests/rrm.c LIBRARIES rr95_music_codecs)
    if(TARGET rrm_convert)
        add_test(NAME rrm_converter COMMAND "${Python3_EXECUTABLE}"
            "${PROJECT_SOURCE_DIR}/tests/test_rrm_converter.py" "$<TARGET_FILE:rrm_convert>" -v)
    endif()

    rr95_add_unit_test(rr95_hq_music_tests NAME hq_music GAME_OBJECTS
        SOURCES tests/hq_music.c src/features/hq_music.c src/features/skip_music_silence.c src/shim/shim_mmio.c ${RR95_HQ_MUSIC_TEST_SOURCES}
        LIBRARIES rr95_music_codecs rr95_port_core rr95_settings winmm user32 ARGS "${CMAKE_CURRENT_BINARY_DIR}/hq-music")
    set_source_files_properties(tests/hq_music.c src/features/hq_music.c src/shim/shim_mmio.c PROPERTIES COMPILE_OPTIONS -Werror)
    target_link_options(rr95_hq_music_tests PRIVATE -Wl,--gc-sections)
    if(RR95_ARCH STREQUAL "x64")
        target_sources(rr95_hq_music_tests PRIVATE "${RR95_GAME_DIR}/bss/MUSICTHREADBSS.CPP")
    endif()

    rr95_add_unit_test(rr95_hq_effects_tests NAME hq_effects GAME_OBJECTS
        SOURCES tests/hq_effects.c src/features/hq_effects.c ${RR95_HQ_EFFECTS_TEST_SOURCES}
            "${RR95_GAME_DIR}/common/MIDIPLAYCOMMON.C"
        LIBRARIES rr95_port_core rr95_settings winmm ARGS "${CMAKE_CURRENT_BINARY_DIR}/hq-effects")
    set_source_files_properties(tests/hq_effects.c src/features/hq_effects.c PROPERTIES COMPILE_OPTIONS -Werror)
    target_link_options(rr95_hq_effects_tests PRIVATE -Wl,--gc-sections)

    rr95_add_unit_test(rr95_race_audio_tests NAME race_audio GAME_OBJECTS
        SOURCES tests/race_audio.c ${RR95_RACE_AUDIO_TEST_SOURCES})
    set_source_files_properties(tests/race_audio.c PROPERTIES COMPILE_OPTIONS -Werror)
    target_link_options(rr95_race_audio_tests PRIVATE -Wl,--gc-sections)

    rr95_add_unit_test(rr95_jessie_audio_tests NAME jessie_video_audio
        SOURCES tests/jessie_video_audio.c src/features/jessie_video_audio.c
        LIBRARIES rr95_settings ARGS "${CMAKE_CURRENT_BINARY_DIR}/jessie-audio")

    rr95_add_unit_test(rr95_ps1_engine_tests NAME ps1_engines GAME_OBJECTS
        SOURCES tests/ps1_engines.c ${RR95_ENGINE_AUDIO_TEST_SOURCES}
        LIBRARIES rr95_settings rr95_port_core ARGS "${CMAKE_CURRENT_BINARY_DIR}/ps1-engines")
    target_link_options(rr95_ps1_engine_tests PRIVATE -Wl,--gc-sections)
    set_source_files_properties(tests/ps1_engines.c PROPERTIES COMPILE_OPTIONS -Werror)

    rr95_add_unit_test(rr95_rev_at_start_tests NAME rev_at_start GAME_OBJECTS
        SOURCES tests/rev_at_start.c src/features/rev_at_start.c ${RR95_REV_AT_START_TEST_SOURCES}
        LIBRARIES rr95_settings ARGS "${CMAKE_CURRENT_BINARY_DIR}/rev-at-start.ini")
    set_source_files_properties(tests/rev_at_start.c src/features/rev_at_start.c PROPERTIES COMPILE_OPTIONS -Werror)
    target_link_options(rr95_rev_at_start_tests PRIVATE -Wl,--gc-sections)

    rr95_add_unit_test(rr95_siren_3do_tests NAME siren_3do GAME_OBJECTS
        SOURCES tests/siren_3do.c ${RR95_COP_SIREN_TEST_SOURCES}
        LIBRARIES rr95_settings rr95_port_core ARGS "${CMAKE_CURRENT_BINARY_DIR}/siren-3do")
    set_source_files_properties(tests/siren_3do.c PROPERTIES COMPILE_OPTIONS -Werror)
    target_link_options(rr95_siren_3do_tests PRIVATE -Wl,--gc-sections)

    rr95_add_unit_test(rr95_ps1_music_tests NAME ps1_music SOURCES tests/ps1_music.c src/features/ps1_music.c
        LIBRARIES rr95_settings rr95_port_core)
    add_test(NAME ps1_music_extractor COMMAND "${Python3_EXECUTABLE}" -m unittest discover
        -s "${PROJECT_SOURCE_DIR}/tests" -p test_ps1_music_extractor.py -v)

    rr95_add_unit_test(rr95_cd_player_tests NAME cd_player SOURCES tests/cd_player.c src/features/cd_player_logic.c
        LIBRARIES rr95_settings ARGS "${CMAKE_CURRENT_BINARY_DIR}/cd-player.ini")

    rr95_add_unit_test(rr95_race_music_tests NAME race_music GAME_OBJECTS
        SOURCES tests/race_music.c src/features/race_music.c src/features/ps1_music.c src/features/skip_music_silence.c ${RR95_RACE_MUSIC_TEST_SOURCES}
        LIBRARIES rr95_port_core rr95_settings user32 OPTIONS -Wno-cast-function-type
        ARGS "${CMAKE_CURRENT_BINARY_DIR}/race-music")
    set_source_files_properties(tests/race_music.c src/features/race_music.c src/features/ps1_music.c PROPERTIES COMPILE_OPTIONS -Werror)
    target_include_directories(rr95_race_music_tests PRIVATE "${RR95_GAME_DIR}")

    set(RR95_MP4_FIXTURE "${CMAKE_CURRENT_BINARY_DIR}/mp4-fixture.mp4")
    set(RR95_MP4_WIDE_FIXTURE "${CMAKE_CURRENT_BINARY_DIR}/mp4-sidebars.mp4")
    if(RR95_POSIX)
        # MP4 decoding uses Media Foundation; other platforms play the original Cinepak videos.
        add_custom_target(rr95_mp4_fixture_data)
    else()
        add_executable(rr95_mp4_fixture tests/mp4_fixture.c)
        target_link_libraries(rr95_mp4_fixture PRIVATE mfplat mfreadwrite mfuuid ole32)
        target_compile_options(rr95_mp4_fixture PRIVATE -Wall -Wextra -Werror)
        rr95_configure_executable(rr95_mp4_fixture)
        add_custom_command(OUTPUT "${RR95_MP4_FIXTURE}" "${RR95_MP4_WIDE_FIXTURE}"
            COMMAND "$<TARGET_FILE:rr95_mp4_fixture>" "${RR95_MP4_FIXTURE}"
            COMMAND "$<TARGET_FILE:rr95_mp4_fixture>" "${RR95_MP4_WIDE_FIXTURE}" --sidebars
            DEPENDS rr95_mp4_fixture VERBATIM)
        add_custom_target(rr95_mp4_fixture_data DEPENDS "${RR95_MP4_FIXTURE}" "${RR95_MP4_WIDE_FIXTURE}")
        rr95_add_unit_test(rr95_mp4_tests NAME mp4 SOURCES tests/mp4.c LIBRARIES rr95_mp4 rr95_port_core
            ARGS "${RR95_MP4_FIXTURE}" "${CMAKE_CURRENT_BINARY_DIR}")
        add_dependencies(rr95_mp4_tests rr95_mp4_fixture_data)
    endif()

    rr95_add_unit_test(rr95_bike_colors_tests NAME bike_colors
        SOURCES tests/bike_colors.c src/features/bike_colors.c src/features/bike_colors_saturn.c src/app/display_strings.c
        LIBRARIES rr95_settings user32 ARGS "${CMAKE_CURRENT_BINARY_DIR}/bike-colors.ini")
    rr95_add_unit_test(rr95_cop_frequency_tests NAME cop_frequency
        SOURCES tests/cop_frequency.c src/features/cop_frequency.c src/app/display_strings.c
        LIBRARIES rr95_settings user32 ARGS "${CMAKE_CURRENT_BINARY_DIR}/cop-frequency.ini"
        "${RR95_GAME_DIR}")
    rr95_add_unit_test(rr95_rider_colors_tests NAME rider_colors
        SOURCES tests/rider_colors.c src/features/rider_colors.c src/features/rider_livery.c src/features/bike_colors.c
            src/features/bike_colors_saturn.c src/features/save_slots.c src/app/display_strings.c
        LIBRARIES rr95_port_core rr95_settings user32 OPTIONS -Wall -Wextra -Werror -Wno-format-truncation
        ARGS "${CMAKE_CURRENT_BINARY_DIR}/rider-colors-test")
    rr95_add_unit_test(rr95_rider_colors_screen_tests NAME rider_colors_screen GAME_OBJECTS
        SOURCES tests/rider_colors_screen.c src/features/rider_livery.c LIBRARIES rr95_api user32 gdi32
        OPTIONS -Wall -Wextra -Werror)
    set_source_files_properties(tests/rider_colors_screen.c PROPERTIES COMPILE_OPTIONS "-fwhole-program;-O2")
    rr95_add_unit_test(rr95_achievements_tests NAME achievements
        SOURCES tests/achievements.c src/features/achievements.c
        LIBRARIES rr95_settings user32 ARGS "${CMAKE_CURRENT_BINARY_DIR}/achievements-test"
        "${RR95_GAME_DIR}")
    rr95_add_unit_test(rr95_cop_aggression_tests NAME cop_aggression
        SOURCES tests/cop_aggression.c src/features/cop_aggression.c src/app/display_strings.c
        LIBRARIES rr95_settings user32 ARGS "${CMAKE_CURRENT_BINARY_DIR}/cop-aggression.ini"
        "${RR95_GAME_DIR}")
    rr95_add_unit_test(rr95_rider_aggression_tests NAME rider_aggression GAME_OBJECTS
        SOURCES tests/rider_aggression.c src/features/rider_aggression.c src/features/rider_aggression_race.c
            src/features/cop_aggression.c src/features/cop_aggression_race.c
            src/app/display_strings.c ${RR95_RIDER_AGGRESSION_TEST_SOURCES}
        LIBRARIES rr95_settings user32 gdi32
        OPTIONS "SHELL:-include \"${PROJECT_SOURCE_DIR}/tests/ps1_controls_declarations.h\""
        ARGS "${CMAKE_CURRENT_BINARY_DIR}/rider-aggression.ini"
        "${RR95_GAME_DIR}")
    set_source_files_properties(tests/rider_aggression.c src/features/rider_aggression.c
        src/features/rider_aggression_race.c PROPERTIES COMPILE_OPTIONS -Werror)
    target_link_options(rr95_rider_aggression_tests PRIVATE -Wl,--gc-sections)
    if(RR95_ARCH STREQUAL "x64")
        target_sources(rr95_rider_aggression_tests PRIVATE src/compat/racer_data_native.c)
    endif()
    rr95_add_unit_test(rr95_lan_adapter_tests NAME lan_adapter SOURCES tests/lan_adapter.c src/features/lan_adapter.c
        LIBRARIES rr95_settings ws2_32 iphlpapi ARGS "${CMAKE_CURRENT_BINARY_DIR}/lan-adapter.ini")
    rr95_add_unit_test(rr95_lan_lobby_tests NAME lan_lobby SOURCES tests/lan_lobby.c src/features/lan_lobby.c)

    rr95_add_unit_test(rr95_clouds_tests NAME clouds SOURCES tests/clouds.c src/features/clouds.c
        LIBRARIES rr95_settings user32 ARGS "${CMAKE_CURRENT_BINARY_DIR}/clouds-test")
    add_test(NAME clouds_3do_extract COMMAND "${Python3_EXECUTABLE}" -m unittest discover
        -s tests -p test_clouds3do.py -v)
    set_tests_properties(clouds_3do_extract PROPERTIES WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}")

    rr95_add_unit_test(rr95_opponents_tests NAME opponents SOURCES tests/opponents.c src/features/opponents.c
        LIBRARIES rr95_port_core rr95_settings ARGS "${CMAKE_CURRENT_BINARY_DIR}/opponents.ini")
    rr95_add_unit_test(rr95_rider_names_tests NAME rider_names SOURCES tests/rider_names.c src/features/rider_names.c
        ARGS "${CMAKE_CURRENT_BINARY_DIR}/rider-names" "${PROJECT_SOURCE_DIR}/assets/rr95data/NAMES.TXT")
    rr95_add_unit_test(rr95_rider_paint_tests NAME rider_paint
        SOURCES tests/rider_paint.c src/features/rider_paint.c src/features/rider_livery.c)
    rr95_add_unit_test(rr95_build_info_tests NAME build_info SOURCES tests/build_info.c src/features/build_info.c src/app/display_strings.c
        ARGS "${CMAKE_CURRENT_BINARY_DIR}/build-info")
    target_include_directories(rr95_build_info_tests PRIVATE "${RR95_GENERATED_DIR}")
    add_dependencies(rr95_build_info_tests rr95_build_info)
    rr95_add_unit_test(rr95_sdl_backend_test NAME sdl3_backend SOURCES tests/sdl_backend.c
        LIBRARIES rr95_sdl3_backend SDL3::SDL3 ARGS "${CMAKE_CURRENT_BINARY_DIR}/sdl_backend")

    rr95_add_unit_test(rr95_ddraw_shim_test NAME ddraw_shim SOURCES tests/ddraw_shim.c src/shim/shim_ddraw.c
        LIBRARIES rr95_sdl3_backend SDL3::SDL3 gdi32 OPTIONS -Wall -Wextra -Werror -Wno-cast-function-type
        ARGS "${CMAKE_CURRENT_BINARY_DIR}/ddraw_shim")
    target_compile_definitions(rr95_ddraw_shim_test PRIVATE WIN32 _WINDOWS CINTERFACE COBJMACROS DIRECTDRAW_VERSION=0x0300)
    rr95_configure_sdk_headers(rr95_ddraw_shim_test)

    rr95_add_unit_test(rr95_sync_shim_test NAME sync_shim SOURCES tests/sync_shim.c src/shim/shim_sync.c
        LIBRARIES rr95_api OPTIONS -Wall -Wextra -Werror -Wno-cast-function-type)

    rr95_add_unit_test(rr95_menu_compositing_tests NAME menu_compositing
        SOURCES tests/menu_compositing.c src/shim/shim_ddraw.c src/features/widescreen.c src/features/race_resolution.c src/features/feature_files.c
            src/features/sharp_text.c src/features/full_color_pictures.c $<TARGET_OBJECTS:rr95_jpeg_objects>
            src/features/full_color_sky.c src/features/race_picture.c
        LIBRARIES rr95_sdl3_backend rr95_settings SDL3::SDL3 gdi32 user32
        OPTIONS -Wall -Wextra -Werror -Wno-cast-function-type ARGS "${CMAKE_CURRENT_BINARY_DIR}/menu-compositing")
    target_include_directories(rr95_menu_compositing_tests PRIVATE "${RR95_GAME_DIR}")
    target_compile_definitions(rr95_menu_compositing_tests PRIVATE
        WIN32 _WINDOWS CINTERFACE COBJMACROS DIRECTDRAW_VERSION=0x0300)

    rr95_add_unit_test(rr95_joystick_shim_test NAME joystick_shim SOURCES tests/joystick_shim.c src/shim/shim_joystick.c
        LIBRARIES rr95_sdl3_backend rr95_port_core SDL3::SDL3 OPTIONS -Wall -Wextra -Werror -Wno-cast-function-type)
    target_compile_definitions(rr95_joystick_shim_test PRIVATE WIN32 _WINDOWS)

    # The MP4 checks need the Media Foundation fixtures, so other platforms run the AVI ones.
    if(RR95_POSIX)
        set(mci_mp4_args)
    else()
        set(mci_mp4_args "${RR95_MP4_FIXTURE}" "${RR95_MP4_WIDE_FIXTURE}")
    endif()
    rr95_add_unit_test(rr95_mci_shim_test NAME mci_shim
        SOURCES tests/mci_shim.c src/shim/shim_mci.c src/features/anniversary_videos.c
            src/features/jessie_video_audio.c src/features/showroom_videos.c
        LIBRARIES rr95_sdl3_backend rr95_port_core rr95_mp4 rr95_music_codecs SDL3::SDL3
        OPTIONS -Wall -Wextra -Werror -Wno-cast-function-type
        ARGS "${CMAKE_CURRENT_BINARY_DIR}/mci_shim" ${mci_mp4_args})
    target_compile_definitions(rr95_mci_shim_test PRIVATE WIN32 _WINDOWS)
    target_link_options(rr95_mci_shim_test PRIVATE -Wl,--wrap=rr_mp4_decode_at
        -Wl,--wrap=rr95_jessie_audio_ready -Wl,--wrap=rr95_jessie_audio_wait)
    add_dependencies(rr95_mci_shim_test rr95_mp4_fixture_data)

    if(NOT RR95_POSIX)
        set(shim_import_args --exe "$<TARGET_FILE:rr95>" --objdump "${RR95_MINGW_ROOT}/bin/objdump.exe")
        if(RR95_PORTABLE_GDI)
            list(APPEND shim_import_args --portable-gdi)
        endif()
        add_test(NAME shim_imports COMMAND "${Python3_EXECUTABLE}"
            "${PROJECT_SOURCE_DIR}/tests/check_shim_imports.py" ${shim_import_args})
    endif()

    rr95_add_unit_test(rr95_gdi_tests NAME portable_gdi SOURCES tests/gdi_native.c LIBRARIES rr95_gdi
        OPTIONS -Wall -Wextra -Wpedantic -Werror ARGS "${PROJECT_SOURCE_DIR}/assets/rr95data/FONTS")
    if(NOT RR95_POSIX)
        # Compares the layer with real Windows GDI.
        rr95_add_unit_test(rr95_gdi_windows_tests NAME portable_gdi_windows
            SOURCES tests/gdi_windows.c tools/fontbake/fontbake_core.c LIBRARIES rr95_gdi gdi32 user32
            ARGS "${PROJECT_SOURCE_DIR}/assets/rr95data/FONTS")
    endif()

    rr95_add_unit_test(rr95_cpp_runtime NAME cpp_runtime SOURCES tests/cpp_runtime.cpp
        OPTIONS -Wall -Wextra -Wpedantic -Werror)

    add_test(NAME postcard_tools COMMAND "${Python3_EXECUTABLE}" -m unittest discover
        -s tests -p test_postcards.py -v)
    add_test(NAME import_safety COMMAND "${Python3_EXECUTABLE}" -m unittest discover
        -s tests -p test_import_source.py -v)
    add_test(NAME build_driver COMMAND "${Python3_EXECUTABLE}" -m unittest discover
        -s tests -p test_build.py -v)
    set_tests_properties(build_driver PROPERTIES WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}" LABELS portability)
    add_test(NAME tool_setup COMMAND "${Python3_EXECUTABLE}" -m unittest discover
        -s tests -p test_setup_tools.py -v)
    set_tests_properties(tool_setup PROPERTIES WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}" LABELS portability)
    add_test(NAME game_functions COMMAND "${Python3_EXECUTABLE}" -m unittest discover
        -s tests -p test_game_functions.py -v)
    set_tests_properties(game_functions PROPERTIES WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}" LABELS portability)
    add_test(NAME game_hooks COMMAND "${Python3_EXECUTABLE}" -m unittest discover
        -s tests -p test_game_hooks.py -v)
    add_test(NAME fork_assembly_provenance COMMAND "${Python3_EXECUTABLE}" -m unittest discover
        -s tests -p test_fork_assembly.py -v)
    add_test(NAME settings_doc COMMAND "${Python3_EXECUTABLE}"
        "${PROJECT_SOURCE_DIR}/scripts/check_settings_doc.py")
    set_tests_properties(postcard_tools import_safety game_hooks fork_assembly_provenance PROPERTIES
        WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}")

    # Native-width foundation checks stay runnable while the original game layouts
    # and resource relocations are being ported. The full game remains a separate target.
    set(portability_targets
        rr95_contract_tests rr95_fixed_math_tests rr95_shim_import_slot_tests rr95_fork_profile_tests
        rr95_object_pool_tests rr95_codec_tests rr95_archive_tests rr95_asset_table_tests rr95_pool_tests rr95_maf_tree_tests rr95_maf_family_tests rr95_maf_runtime_tests rr95_pglc_runtime_tests rr95_cel_runtime_tests rr95_animation_runtime_tests rr95_course_tree_tests rr95_course_runtime_tests rr95_track_runtime_tests rr95_entity_runtime_tests rr95_draw_distance_tests rr95_cpp_runtime
        rr95_sdl_link_test rr95_port_tests rr95_display_settings_tests rr95_wide_layout_tests
        rr95_display_menu_tests rr95_menu_navigation_tests rr95_menu_runtime_tests rr95_save_runtime_tests rr95_save_slots_tests
        rr95_menu_help_shadow_tests rr95_options_shadow_tests
        rr95_full_color_twin_tests rr95_detail_art_tests rr95_full_color_picture_tests
        rr95_jpeg_compat rr95_screen_runtime_tests rr95_race_records_tests rr95_network_runtime_tests
        rr95_distance_haze_tests rr95_language_tests
        rr95_side_blur_tests rr95_window_place_tests rr95_window_memory_tests
        rr95_game_folder_tests rr95_pad_tests rr95_input_source_tests rr95_audio_tests rr95_video_tests
        rr95_hq_effects_tests rr95_race_audio_tests rr95_hq_music_tests rr95_sound_mix_tests rr95_race_music_tests rr95_ps1_engine_tests
        rr95_klub_grudge_tests rr95_grudges_tests
        rr95_midi_runtime_tests rr95_background_audio_tests rr95_video_runtime_tests rr95_mci_shim_test
        rr95_native120_tests rr95_frame_limit_tests rr95_rrm_tests rr95_sdl_backend_test rr95_ddraw_shim_test
        rr95_sync_shim_test rr95_joystick_shim_test rr95_gdi_tests)
    if(RR95_ARCH STREQUAL "x64")
        list(APPEND portability_targets rr95_far_texture_maf_tests)
    endif()
    foreach(target IN LISTS portability_targets)
        get_target_property(test_name ${target} RR95_TEST_NAME)
        set_tests_properties(${test_name} PROPERTIES LABELS portability)
    endforeach()
    add_custom_target(rr95_portability_checks
        COMMAND "${CMAKE_CTEST_COMMAND}" --output-on-failure -L portability
        DEPENDS ${portability_targets} rr95_header_checks rr95_resources
        WORKING_DIRECTORY "${CMAKE_BINARY_DIR}" USES_TERMINAL VERBATIM)

    if(RR95_POSIX)
        return()
    endif()
    add_custom_target(rr95_player_package_check
        COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/tests/check_runtime_dependencies.py"
            --bin "$<TARGET_FILE_DIR:rr95>" --objdump "${CMAKE_OBJDUMP}" --arch "${RR95_ARCH}" --player
        DEPENDS rr95 USES_TERMINAL VERBATIM)

    get_property(unit_tests GLOBAL PROPERTY RR95_UNIT_TESTS)
    list(TRANSFORM unit_tests REPLACE "^(.+)$" "$<TARGET_FILE_NAME:\\1>")
    add_test(NAME runtime_package COMMAND "${Python3_EXECUTABLE}"
        "${PROJECT_SOURCE_DIR}/tests/check_runtime_dependencies.py"
        --bin "$<TARGET_FILE_DIR:rr95_cpp_runtime>" --objdump "${CMAKE_OBJDUMP}" --arch "${RR95_ARCH}"
        --language-fixtures "${CMAKE_CURRENT_BINARY_DIR}/language-fixtures"
        --mp4-fixture "${RR95_MP4_FIXTURE}"
        --mp4-wide-fixture "${RR95_MP4_WIDE_FIXTURE}"
        --executables ${unit_tests})
    set(runtime_package_dependencies contracts sdl3_runtime cpp_runtime jpeg_compat port_units audio_units
        game_folder pad_units video_units)
    if(RR95_ARCH STREQUAL "x86")
        list(APPEND runtime_package_dependencies compiler_behavior)
    endif()
    set_tests_properties(runtime_package PROPERTIES TIMEOUT 300 DEPENDS "${runtime_package_dependencies}")
endif()

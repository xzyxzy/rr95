# POSIX builds compile the game against a Win32 subset implemented on top of the C library
# and SDL3. Paths keep their Windows shape inside the program and are translated at the
# file system boundary, so the Windows path logic in the game and the port runs unchanged.
set(RR95_POSIX_DIR "${PROJECT_SOURCE_DIR}/src/platform/posix")
set(RR95_POSIX_PRELUDE "${RR95_POSIX_DIR}/include/rr95_posix_prelude.h")

include_directories(SYSTEM "${RR95_POSIX_DIR}/include")
string(APPEND CMAKE_C_FLAGS " -include \"${RR95_POSIX_PRELUDE}\"")
string(APPEND CMAKE_CXX_FLAGS " -include \"${RR95_POSIX_PRELUDE}\"")
# The game was written for compilers where char is signed and a multiply-add is two rounded
# steps. ARM compilers default to unsigned char and fused multiply-add, so say so on every CPU.
foreach(language C CXX)
    string(APPEND CMAKE_${language}_FLAGS " -fsigned-char -ffp-contract=off")
endforeach()
# Source and build folders stay out of the program's strings and debug information.
foreach(language C CXX)
    string(APPEND CMAKE_${language}_FLAGS " -ffile-prefix-map=${PROJECT_SOURCE_DIR}/="
        " -ffile-prefix-map=${PROJECT_BINARY_DIR}/=")
endforeach()

set(THREADS_PREFER_PTHREAD_FLAG ON)
find_package(Threads REQUIRED)

add_library(rr95_posix STATIC
    "${RR95_POSIX_DIR}/paths.c"
    "${RR95_POSIX_DIR}/crt.c"
    "${RR95_POSIX_DIR}/handles.c"
    "${RR95_POSIX_DIR}/kernel_files.c"
    "${RR95_POSIX_DIR}/kernel_sync.c"
    "${RR95_POSIX_DIR}/kernel_misc.c"
    "${RR95_POSIX_DIR}/nls.c"
    "${RR95_POSIX_DIR}/modules.c"
    "${RR95_POSIX_DIR}/user.c"
    "${RR95_POSIX_DIR}/gdi_extra.c"
    "${PROJECT_SOURCE_DIR}/src/shim/shim_gdi.c"
    "${RR95_POSIX_DIR}/registry.c"
    "${RR95_POSIX_DIR}/winmm.c"
    "${RR95_POSIX_DIR}/midi_synth.c"
    "${RR95_POSIX_DIR}/sockets.c"
    "${RR95_POSIX_DIR}/shell.c"
    "${RR95_POSIX_DIR}/tapi.c"
    "${RR95_POSIX_DIR}/system_alloc.c")
target_include_directories(rr95_posix PRIVATE "${RR95_POSIX_DIR}")
target_link_libraries(rr95_posix PUBLIC rr95_api rr95_gdi Threads::Threads SDL3::SDL3 ${CMAKE_DL_LIBS} m)
# GDI is the portable drawing layer, under the plain Win32 names.
target_link_options(rr95_posix INTERFACE "LINKER:--undefined=rr95_posix_fonts_linked")
set_source_files_properties("${PROJECT_SOURCE_DIR}/src/shim/shim_gdi.c" PROPERTIES COMPILE_DEFINITIONS RR95_GDI_PUBLIC_NAMES)
target_compile_options(rr95_posix PRIVATE -Wall -Wextra -Werror)
target_compile_definitions(rr95_posix PRIVATE RR95_POSIX_PATHS_IMPLEMENTATION)

set(RR95_FLUIDSYNTH AUTO CACHE STRING "MIDI music through FluidSynth: AUTO when found, ON required, OFF silent")
set_property(CACHE RR95_FLUIDSYNTH PROPERTY STRINGS AUTO ON OFF)
if(NOT RR95_FLUIDSYNTH STREQUAL "OFF")
    find_package(PkgConfig)
    if(PKG_CONFIG_FOUND)
        pkg_check_modules(FLUIDSYNTH IMPORTED_TARGET fluidsynth>=2.2)
    endif()
    if(FLUIDSYNTH_FOUND)
        target_link_libraries(rr95_posix PRIVATE PkgConfig::FLUIDSYNTH)
        set_source_files_properties("${RR95_POSIX_DIR}/midi_synth.c" PROPERTIES COMPILE_DEFINITIONS RR95_FLUIDSYNTH)
        set(bank_dir "$<TARGET_FILE_DIR:rr95>/rr95data/SOUNDFONTS/default")
        add_custom_target(rr95_soundfont
            COMMAND "${CMAKE_COMMAND}" -E make_directory "${bank_dir}"
            COMMAND "${CMAKE_COMMAND}" -E copy_if_different
                "${PROJECT_SOURCE_DIR}/assets/linux/GM.sf2" "${bank_dir}/GM.sf2"
            VERBATIM)
        message(STATUS "MIDI music: FluidSynth ${FLUIDSYNTH_VERSION}")
    elseif(RR95_FLUIDSYNTH STREQUAL "ON")
        message(FATAL_ERROR "RR95_FLUIDSYNTH is ON, but pkg-config finds no fluidsynth 2.2 or newer")
    else()
        message(STATUS "MIDI music: silent, no fluidsynth 2.2 or newer found")
    endif()
endif()

# The Windows build links these system import libraries; here they all resolve to rr95_posix.
foreach(library gdi32 user32 winmm msacm32 ws2_32 iphlpapi comctl32 ole32 mfuuid mfplat mfreadwrite)
    add_library(${library} INTERFACE)
    target_link_libraries(${library} INTERFACE rr95_posix)
endforeach()

# The exe's own string table, from the same .RC sources the Windows resource compiler reads.
function(rr95_posix_resources target)
    set(output "${RR95_GENERATED_DIR}/rr95_exe_strings.c")
    add_custom_command(OUTPUT "${output}"
        COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/scripts/rc_strings.py"
            "${RR95_GAME_DIR}/STRINGS.RC" "${output}"
        DEPENDS "${PROJECT_SOURCE_DIR}/scripts/rc_strings.py" "${RR95_GAME_DIR}/STRINGS.RC"
        VERBATIM)
    add_library(${target} OBJECT "${output}")
    target_include_directories(${target} PRIVATE "${RR95_POSIX_DIR}")
endfunction()

# Headless CMake wrapper for gearmulator-md-mm's mdLib (Machinedrum & Monomachine).
# Builds ONLY the CPU/DSP cores and device library — zero JUCE, RmlUi, or GUI deps.
# SPDX-License-Identifier: GPL-3.0-only
cmake_minimum_required(VERSION 3.15)
project(maquina_elektron LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
set(BUILD_SHARED_LIBS OFF)
set(BUILD_TESTING OFF CACHE BOOL "" FORCE)

set(ASMJIT_STATIC TRUE CACHE BOOL "" FORCE)
set(ASMJIT_NO_INSTALL TRUE CACHE BOOL "" FORCE)
set(DSP56300_DEBUGGER OFF CACHE BOOL "" FORCE)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

set(MAQUINA_ELEKTRON_MARCH "native" CACHE STRING "Target CPU architecture for -march= (empty for portable)")
set(MAQUINA_ELEKTRON_LTO ON CACHE BOOL "Enable GCC/Clang LTO (-flto=auto -ffat-lto-objects) for mdLib/68kEmu/dsp56kEmu")
set(MAQUINA_ELEKTRON_PGO "none" CACHE STRING "GCC PGO mode: none, generate, or use")
set(MAQUINA_ELEKTRON_PGO_DIR "" CACHE PATH "Directory for GCC PGO .gcda profile data")

if(NOT MSVC)
    # Match gearmulator's high-perf Linux release flags (base.cmake) for the DSP/MCU cores.
    # mdhardware.cpp and synthLib/midiClock.cpp locally override with -fno-fast-math.
    set(_opt_flags "-Ofast -fno-stack-protector -fomit-frame-pointer -fno-semantic-interposition -DNDEBUG -DRELEASE")
    if(MAQUINA_ELEKTRON_MARCH)
        set(_opt_flags "${_opt_flags} -march=${MAQUINA_ELEKTRON_MARCH}")
    elseif(CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86|x86_64|amd64|AMD64|i[3-6]86)$")
        set(_opt_flags "${_opt_flags} -msse2")
    endif()
    if(MAQUINA_ELEKTRON_LTO AND CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
        set(_opt_flags "${_opt_flags} -flto=auto -ffat-lto-objects")
    endif()
    set(CMAKE_C_FLAGS_RELEASE "${CMAKE_C_FLAGS_RELEASE} ${_opt_flags}")
    set(CMAKE_CXX_FLAGS_RELEASE "${CMAKE_CXX_FLAGS_RELEASE} ${_opt_flags}")
    set(CMAKE_CXX_VISIBILITY_PRESET hidden)
    set(CMAKE_C_VISIBILITY_PRESET hidden)
    set(CMAKE_VISIBILITY_INLINES_HIDDEN ON)
endif()

set(GM_SRC "${CMAKE_CURRENT_SOURCE_DIR}/third_party/gearmulator-md-mm/source")

# 3rdparty: only libresample
add_subdirectory("${GM_SRC}/3rdparty/libresample" "${CMAKE_CURRENT_BINARY_DIR}/libresample")

# CPU cores: dsp56300 (asmjit + dsp56kBase + dsp56kEmu) and mc68k (ColdFire/68K)
add_subdirectory("${GM_SRC}/cpu/dsp56300/source/asmjit" "${CMAKE_CURRENT_BINARY_DIR}/asmjit")
add_subdirectory("${GM_SRC}/cpu/dsp56300/source/dsp56kBase" "${CMAKE_CURRENT_BINARY_DIR}/dsp56kBase")
add_subdirectory("${GM_SRC}/cpu/dsp56300/source/dsp56kEmu" "${CMAKE_CURRENT_BINARY_DIR}/dsp56kEmu")
if(UNIX AND NOT APPLE AND EXISTS "${GM_SRC}/cpu/dsp56300/source/vtuneSdk/CMakeLists.txt")
    add_subdirectory("${GM_SRC}/cpu/dsp56300/source/vtuneSdk" "${CMAKE_CURRENT_BINARY_DIR}/vtuneSdk")
endif()

add_subdirectory("${GM_SRC}/cpu/mc68k" "${CMAKE_CURRENT_BINARY_DIR}/mc68k")
target_include_directories(68kEmu PUBLIC "${GM_SRC}/cpu")

# Framework: baseLib, synthLib, hardwareLib
add_subdirectory("${GM_SRC}/framework/baseLib" "${CMAKE_CURRENT_BINARY_DIR}/baseLib")
add_subdirectory("${GM_SRC}/framework/synthLib" "${CMAKE_CURRENT_BINARY_DIR}/synthLib")
add_subdirectory("${GM_SRC}/framework/hardwareLib" "${CMAKE_CURRENT_BINARY_DIR}/hardwareLib")

# Elektron Machinedrum & Monomachine device library
add_subdirectory("${GM_SRC}/elektron/md/mdLib" "${CMAKE_CURRENT_BINARY_DIR}/mdLib")

# Optional GCC Profile-Guided Optimization across the hot emulation targets
if(NOT MAQUINA_ELEKTRON_PGO STREQUAL "none" AND CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    if(NOT MAQUINA_ELEKTRON_PGO_DIR)
        message(FATAL_ERROR "MAQUINA_ELEKTRON_PGO_DIR must be set when MAQUINA_ELEKTRON_PGO=${MAQUINA_ELEKTRON_PGO}")
    endif()
    file(MAKE_DIRECTORY "${MAQUINA_ELEKTRON_PGO_DIR}")
    set(_pgo_targets mdLib 68kEmu dsp56kEmu dsp56kBase synthLib hardwareLib libresample)
    if(MAQUINA_ELEKTRON_PGO STREQUAL "generate")
        set(_pgo_flags "-fprofile-generate=${MAQUINA_ELEKTRON_PGO_DIR}" "-fprofile-update=atomic")
    elseif(MAQUINA_ELEKTRON_PGO STREQUAL "use")
        set(_pgo_flags "-fprofile-use=${MAQUINA_ELEKTRON_PGO_DIR}" "-fprofile-correction" "-Wno-coverage-mismatch" "-Wno-missing-profile")
    else()
        message(FATAL_ERROR "MAQUINA_ELEKTRON_PGO must be none, generate, or use")
    endif()
    foreach(_t IN LISTS _pgo_targets)
        if(TARGET ${_t})
            target_compile_options(${_t} PRIVATE "$<$<CONFIG:Release>:${_pgo_flags}>")
        endif()
    endforeach()
    message(STATUS "Maquina Elektron GCC PGO=${MAQUINA_ELEKTRON_PGO} (${MAQUINA_ELEKTRON_PGO_DIR})")
endif()

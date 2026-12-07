cmake_minimum_required(VERSION 3.21) # CMakePresets.json version 3

project(one_spi_pc
        VERSION 0.1.0
        DESCRIPTION "Anybus ONE Fast SPI host on a PC through a USB SPI master"
        LANGUAGES C)

# C99 is set per target below (the driver's requirement), not globally:
# hidapi's Linux backend needs the compiler's default GNU dialect.
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# ------------------------------------------------------------------------------
# Options
# ------------------------------------------------------------------------------

# Where the Anybus Studio headers of the configuration live.
set(ONE_CONFIG_DIR "${CMAKE_CURRENT_SOURCE_DIR}/config" CACHE PATH
    "Directory holding the Anybus Studio generated headers")

# The SPI master on the PC: a port directory under port/.
set(ONE_PORT "mcp2210" CACHE STRING "SPI master port, a directory under port/: mcp2210 (Microchip MCP2210)")
file(GLOB ONE_PORT_FILES RELATIVE "${CMAKE_CURRENT_SOURCE_DIR}/port" "${CMAKE_CURRENT_SOURCE_DIR}/port/*/CMakeLists.txt")
list(TRANSFORM ONE_PORT_FILES REPLACE "/CMakeLists.txt$" "")
set_property(CACHE ONE_PORT PROPERTY STRINGS ${ONE_PORT_FILES})
if(NOT ONE_PORT IN_LIST ONE_PORT_FILES)
    message(FATAL_ERROR "ONE_PORT is \"${ONE_PORT}\"; use one of: ${ONE_PORT_FILES}.")
endif()

# The settings of abo-host, the driver and msgc: the port's own abo_settings.h,
# else the one the PC ports share.
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/port/${ONE_PORT}/abo_settings.h")
    set(ONE_SETTINGS_DIR "${CMAKE_CURRENT_SOURCE_DIR}/port/${ONE_PORT}")
else()
    set(ONE_SETTINGS_DIR "${CMAKE_CURRENT_SOURCE_DIR}/port/common")
endif()

# ------------------------------------------------------------------------------
# Warnings
# ------------------------------------------------------------------------------

if(MSVC)
    set(ONE_WARNINGS /W4 /wd4204)
    add_compile_definitions(_CRT_SECURE_NO_WARNINGS)
else()
    set(ONE_WARNINGS -Wall -Wextra -pedantic)
endif()

# ------------------------------------------------------------------------------
# The abo-host library, a git submodule: the Fast SPI driver, and with a
# message channel area in the frame also msgc, its channel and the parameter
# server.
# ------------------------------------------------------------------------------

set(ONE_HOST_DIR "${CMAKE_CURRENT_SOURCE_DIR}/lib/abo-host")
if(NOT EXISTS "${ONE_HOST_DIR}/inc/abo_port.h")
    message(FATAL_ERROR "abo-host not found in ${ONE_HOST_DIR}. "
        "Run: git submodule update --init --recursive")
endif()
add_subdirectory("${ONE_HOST_DIR}" abo-host)

# ------------------------------------------------------------------------------
# The port: abo_port.h and pc_port.h on a PC, for the SPI master ONE_PORT names.
# ------------------------------------------------------------------------------

# What every PC port shares: pc_port.h and the microsecond clock.
add_library(one_pc_common STATIC port/common/pc_clock.c port/common/pc_port.c)
target_include_directories(one_pc_common PUBLIC port/common)
target_link_libraries(one_pc_common PUBLIC abo_host)
if(WIN32)
    target_link_libraries(one_pc_common PUBLIC winmm) # timeBeginPeriod
endif()
target_compile_options(one_pc_common PRIVATE ${ONE_WARNINGS})

add_subdirectory(port/${ONE_PORT})
set(ONE_PORT_TARGET one_port_${ONE_PORT})
target_compile_options(${ONE_PORT_TARGET} PRIVATE ${ONE_WARNINGS})
message(STATUS "SPI master: ${ONE_PORT}")

# ------------------------------------------------------------------------------
# Programs
# ------------------------------------------------------------------------------

# The example drive: a cyclic main loop with status output and CLI, and the
# message channel (app/app_msgc.c).
add_executable(one_spi app/main.c app/app_msgc.c app/app_log.c)
target_link_libraries(one_spi PRIVATE abo_host ${ONE_PORT_TARGET})
target_compile_options(one_spi PRIVATE ${ONE_WARNINGS})

set_target_properties(one_pc_common ${ONE_PORT_TARGET} one_spi PROPERTIES
    C_STANDARD 99
    C_STANDARD_REQUIRED ON
    C_EXTENSIONS OFF)

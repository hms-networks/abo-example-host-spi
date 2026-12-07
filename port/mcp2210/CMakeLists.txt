# Host port for the HMS SPI driver on a PC: Microchip MCP2210 USB-to-SPI bridge over hidapi.
# Expects the one_pc_common target from the parent.

set(ONE_MCP2210_CS_PIN 2 CACHE STRING "MCP2210 GP pin (0..8) wired to the ONE's chip select")
set(ONE_MCP2210_BITRATE_HZ 1000000 CACHE STRING "SPI clock in Hz; 0 = automatic (about 3 MHz)")
set(ONE_MCP2210_SERIAL "" CACHE STRING "USB serial number of the MCP2210 to use; empty = first found")
set(ONE_MCP2210_MIN_TIMEOUT_MS 50 CACHE STRING "Floor for the SPI transfer timeout, in ms")

option(ONE_FETCH_HIDAPI "Download and build hidapi (otherwise find_package(hidapi))" ON)

if(ONE_FETCH_HIDAPI)
    include(FetchContent)
    set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)  # static hidapi: no DLL next to the .exe
    set(HIDAPI_WITH_LIBUSB OFF CACHE BOOL "" FORCE) # Linux: use hidraw
    set(HIDAPI_BUILD_HIDTEST OFF CACHE BOOL "" FORCE)
    FetchContent_Declare(hidapi
        GIT_REPOSITORY https://github.com/libusb/hidapi.git
        GIT_TAG        hidapi-0.15.0
        GIT_SHALLOW    TRUE)
    FetchContent_MakeAvailable(hidapi)
else()
    find_package(hidapi REQUIRED)
endif()

add_library(one_port_mcp2210 STATIC
    src/mcp2210.c
    src/port_mcp2210.c)
target_include_directories(one_port_mcp2210 PUBLIC inc)
target_link_libraries(one_port_mcp2210 PUBLIC one_pc_common PRIVATE hidapi::hidapi)
target_compile_definitions(one_port_mcp2210 PUBLIC
    ONE_MCP2210_CS_PIN=${ONE_MCP2210_CS_PIN}
    ONE_MCP2210_BITRATE_HZ=${ONE_MCP2210_BITRATE_HZ}u
    ONE_MCP2210_SERIAL="${ONE_MCP2210_SERIAL}"
    ONE_MCP2210_MIN_TIMEOUT_MS=${ONE_MCP2210_MIN_TIMEOUT_MS}u)

cmake_minimum_required(VERSION 3.16)
project(rover_server VERSION 1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type")

# ---- Optional subsystems (default ON: default build unchanged) ----
option(ROVER_WITH_CAMERA "Build V4L2 capture + MJPEG camera streaming (needs libjpeg)" ON)

# ---- Find packages -----------------------------------------
find_package(PkgConfig REQUIRED)

# libgpiod
pkg_check_modules(GPIOD REQUIRED libgpiod)

# libsystemd (watchdog notify)
pkg_check_modules(SYSTEMD REQUIRED libsystemd)

# libjpeg (camera only)
if(ROVER_WITH_CAMERA)
    find_package(JPEG REQUIRED)
endif()

# OpenSSL (for WebSocket SHA1/Base64)
find_package(OpenSSL REQUIRED)

# Threads
find_package(Threads REQUIRED)

# ---- Sources ------------------------------------------------
set(SOURCES
    src/main.cpp
    src/Config.cpp
    src/serial/TeensyBridge.cpp
    src/wifi/WifiServer.cpp
    src/webui/WebUiServer.cpp
    src/gpio/GpioController.cpp
    src/ota/TeensyOta.cpp
)

if(ROVER_WITH_CAMERA)
    list(APPEND SOURCES src/camera/CameraStream.cpp)
endif()

# ---- Core command handlers (routed by dispatchCommand in main.cpp) ----
set(COMMAND_SOURCES
    src/commands/CommandContext.cpp
    src/commands/PowerCommands.cpp
    src/commands/SystemCommands.cpp
    src/commands/TuningCommands.cpp
    src/commands/DriveCommands.cpp
    src/commands/OtaCommands.cpp
    src/commands/DiagCommands.cpp
)

# ---- Module system ------------------------------------------
set(MODULE_FRAMEWORK
    src/module/ModuleRegistry.cpp
    src/module/ModuleConf.cpp
)

# Auto-discover all modules under src/modules/*/
file(GLOB_RECURSE MODULE_SOURCES src/modules/*/*.cpp)

add_executable(rover_server ${SOURCES} ${COMMAND_SOURCES} ${MODULE_FRAMEWORK} ${MODULE_SOURCES})

target_include_directories(rover_server PRIVATE
    src
    ${GPIOD_INCLUDE_DIRS}
    ${JPEG_INCLUDE_DIRS}
    ${SYSTEMD_INCLUDE_DIRS}
)

if(ROVER_WITH_CAMERA)
    target_compile_definitions(rover_server PRIVATE ROVER_WITH_CAMERA=1)
else()
    target_compile_definitions(rover_server PRIVATE ROVER_WITH_CAMERA=0)
endif()

target_link_libraries(rover_server PRIVATE
    ${GPIOD_LIBRARIES}
    ${JPEG_LIBRARIES}
    ${SYSTEMD_LIBRARIES}
    OpenSSL::SSL
    OpenSSL::Crypto
    Threads::Threads
    stdc++fs   # std::filesystem on older GCC
)

target_compile_options(rover_server PRIVATE
    -Wall -Wextra -O2
    ${GPIOD_CFLAGS_OTHER}
)

# ---- Install -----------------------------------------------
install(TARGETS rover_server DESTINATION /usr/local/bin)
install(FILES scripts/rover.service
        DESTINATION /etc/systemd/system)
install(FILES scripts/rover.conf.example
        DESTINATION /etc/rover
        RENAME rover.conf
        OPTIONAL)
install(DIRECTORY sounds/
        DESTINATION /opt/rover/sounds
        OPTIONAL)
install(DIRECTORY modules/
        DESTINATION /etc/rover/modules
        OPTIONAL)

# ---- Summary -----------------------------------------------
message(STATUS "=== Rover Server Build Configuration ===")
message(STATUS "  Build type : ${CMAKE_BUILD_TYPE}")
message(STATUS "  Install to : ${CMAKE_INSTALL_PREFIX}")
message(STATUS "  Camera     : ${ROVER_WITH_CAMERA}")

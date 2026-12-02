cmake_minimum_required(VERSION 3.21)
project(Skreensaver VERSION 0.2.2 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
find_package(Qt6 6.4 REQUIRED COMPONENTS Widgets OpenGLWidgets OpenGL DBus)
include(GNUInstallDirs)

set(SKREENSAVER_SOURCES
    src/main.cpp
    src/playback_audio.cpp
    src/attractor_pack_renderer.cpp
    src/attractor_pack_scene.cpp
    src/circler_scene.cpp
    src/fog_scene.cpp
    src/crawler_scene.cpp
    src/golden_torus_scene.cpp
    src/idle_monitor.h
)
if(WIN32)
    list(APPEND SKREENSAVER_SOURCES src/idle_monitor_windows.cpp)
else()
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(Wayland REQUIRED IMPORTED_TARGET wayland-client)
    pkg_get_variable(protocols_directory wayland-protocols pkgdatadir)
    find_program(wayland_scanner wayland-scanner REQUIRED)
    set(idle_protocol "${protocols_directory}/staging/ext-idle-notify/ext-idle-notify-v1.xml")
    if(NOT EXISTS "${idle_protocol}")
        message(FATAL_ERROR "Install wayland-protocols with ext-idle-notify-v1 support.")
    endif()
    set(idle_header "${CMAKE_CURRENT_BINARY_DIR}/idle-notify-client.h")
    set(idle_code "${CMAKE_CURRENT_BINARY_DIR}/idle-notify-protocol.c")
    add_custom_command(
        OUTPUT "${idle_header}" "${idle_code}"
        COMMAND "${wayland_scanner}" client-header "${idle_protocol}" "${idle_header}"
        COMMAND "${wayland_scanner}" private-code "${idle_protocol}" "${idle_code}"
        DEPENDS "${idle_protocol}"
        VERBATIM
    )
    list(APPEND SKREENSAVER_SOURCES src/idle_monitor.cpp "${idle_header}" "${idle_code}")
endif()
qt_add_executable(skreensaver ${SKREENSAVER_SOURCES})
target_include_directories(skreensaver PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
target_link_libraries(skreensaver PRIVATE Qt6::Widgets Qt6::OpenGLWidgets Qt6::OpenGL Qt6::DBus)
if(WIN32)
    target_link_libraries(skreensaver PRIVATE ole32 uuid)
else()
    target_link_libraries(skreensaver PRIVATE PkgConfig::Wayland)
endif()
file(GLOB_RECURSE shaders CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/shaders/*")
if(NOT shaders)
    message(FATAL_ERROR "No shader resources found")
endif()
qt_add_resources(skreensaver saver_shaders PREFIX / BASE "${CMAKE_CURRENT_SOURCE_DIR}" FILES ${shaders})
qt_add_resources(skreensaver branding PREFIX / FILES assets/skreensaver.png)
install(TARGETS skreensaver RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}")
if(NOT WIN32)
    configure_file(skreensaver.desktop.in skreensaver.desktop @ONLY)
    install(FILES "${CMAKE_CURRENT_BINARY_DIR}/skreensaver.desktop" DESTINATION "${CMAKE_INSTALL_DATADIR}/applications")
endif()

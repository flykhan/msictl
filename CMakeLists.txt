cmake_minimum_required(VERSION 3.21)
project(msictl VERSION 0.2.1 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

find_package(Qt6 REQUIRED COMPONENTS Core Gui DBus Widgets)
find_package(PkgConfig REQUIRED)
pkg_check_modules(HIDAPI REQUIRED IMPORTED_TARGET hidapi-hidraw)
include(GNUInstallDirs)

add_library(msictl_core STATIC
    src/core/types.cpp
    src/core/ec.cpp
    src/core/fan_controller.cpp
    src/core/keyboard.cpp
    src/core/keyboard_presets.cpp
    src/core/hotkey_listener.cpp
)
target_include_directories(msictl_core PUBLIC src)
target_link_libraries(msictl_core PUBLIC Qt6::Core Qt6::Gui PkgConfig::HIDAPI)

add_executable(msictl-daemon
    src/daemon/main.cpp
    src/daemon/daemon.cpp
)
target_link_libraries(msictl-daemon PRIVATE msictl_core Qt6::DBus)

add_executable(msictl
    src/cli/main.cpp
)
target_link_libraries(msictl PRIVATE msictl_core Qt6::Core Qt6::DBus)

add_executable(msictl-gui
    src/gui/main.cpp
    src/gui/mainwindow.cpp
    src/gui/curvewidget.cpp
    src/gui/keyboardwidget.cpp
    resources/msictl.qrc
)
target_link_libraries(msictl-gui PRIVATE Qt6::Widgets Qt6::DBus)

configure_file(
    ${CMAKE_CURRENT_SOURCE_DIR}/resources/org.msictl.Gui.service.in
    ${CMAKE_CURRENT_BINARY_DIR}/org.msictl.Gui.service
    @ONLY
)

install(TARGETS msictl msictl-gui msictl-daemon
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)
install(FILES resources/icons/msictl.svg
    DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps
)
foreach(icon_size IN ITEMS 16 24 32 48 64 128 256 512)
    install(FILES resources/icons/msictl-${icon_size}.png
        DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/${icon_size}x${icon_size}/apps
        RENAME msictl.png
    )
endforeach()
install(FILES resources/msictl-gui.desktop
    DESTINATION ${CMAKE_INSTALL_DATADIR}/applications
)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/org.msictl.Gui.service
    DESTINATION ${CMAKE_INSTALL_DATADIR}/dbus-1/services
)
install(FILES
    man/msictl.1
    man/msictl-gui.1
    DESTINATION ${CMAKE_INSTALL_MANDIR}/man1
)
install(FILES
    man/msictl-daemon.8
    DESTINATION ${CMAKE_INSTALL_MANDIR}/man8
)

enable_testing()
add_executable(test_fan tests/test_fan.cpp)
target_link_libraries(test_fan PRIVATE msictl_core)
add_test(NAME fan-core COMMAND test_fan)

add_executable(test_kbd tests/test_kbd.cpp)
target_link_libraries(test_kbd PRIVATE msictl_core)
add_test(NAME keyboard-core COMMAND test_kbd)

add_executable(test_presets tests/test_presets.cpp)
target_link_libraries(test_presets PRIVATE msictl_core)
add_test(NAME keyboard-presets COMMAND test_presets)

add_executable(test_hotkey tests/test_hotkey.cpp)
target_link_libraries(test_hotkey PRIVATE msictl_core)
add_test(NAME hotkey-core COMMAND test_hotkey)

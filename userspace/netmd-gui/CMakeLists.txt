cmake_minimum_required(VERSION 3.16)
project(netmd-gui VERSION 1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
include(GNUInstallDirs)

find_package(Qt6 REQUIRED COMPONENTS Quick Widgets)
find_package(KF6Kirigami REQUIRED)
find_package(PkgConfig REQUIRED)
pkg_check_modules(LIBUSB REQUIRED IMPORTED_TARGET libusb-1.0)
pkg_check_modules(LIBGCRYPT REQUIRED IMPORTED_TARGET libgcrypt)

add_library(netmdcore STATIC
    ../libnetmd-core/netmd_core.c
    ../libnetmd-core/netmd_frames.c
    ../libnetmd-core/netmd_secure.c)
target_include_directories(netmdcore PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/../libnetmd-core
    ${CMAKE_CURRENT_SOURCE_DIR}/../../include)
target_link_libraries(netmdcore PUBLIC PkgConfig::LIBUSB PkgConfig::LIBGCRYPT)

qt_standard_project_setup()
qt_add_executable(netmd-gui
    src/main.cpp
    src/devicebackend.cpp
    src/deviceworker.cpp
    netmd-gui.qrc)
target_link_libraries(netmd-gui PRIVATE Qt6::Quick Qt6::Widgets KF6::Kirigami netmdcore)

install(TARGETS netmd-gui RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES netmd-gui.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
# SPDX-License-Identifier: BSD-3-Clause

cmake_minimum_required(VERSION 3.16)

project(lirio-appstore VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(GNUInstallDirs)

find_package(CutefishToolkit REQUIRED)
find_package(ZLIB REQUIRED)

file(GLOB STORE_ICONS CONFIGURE_DEPENDS ${PROJECT_SOURCE_DIR}/icons/*.svg)
set(STORE_EMBEDDED ${CMAKE_CURRENT_BINARY_DIR}/icons.cpp)
string(REPLACE ";" "|" STORE_ICON_LIST "${STORE_ICONS}")
add_custom_command(OUTPUT ${STORE_EMBEDDED}
    COMMAND ${CMAKE_COMMAND} -DOUTPUT=${STORE_EMBEDDED}
            -DFILES=${STORE_ICON_LIST} -P ${PROJECT_SOURCE_DIR}/cmake/EmbedIcons.cmake
    DEPENDS ${STORE_ICONS} ${PROJECT_SOURCE_DIR}/cmake/EmbedIcons.cmake
    VERBATIM)

add_executable(lirio-appstore
    src/main.cpp
    src/appimage.cpp
    src/appimage_deps.cpp
    src/catalog.cpp
    src/detail.cpp
    src/featured.cpp
    src/flatpak.cpp
    src/installer.cpp
    src/widgets.cpp
    src/home.cpp
    src/sidebar.cpp
    src/storewindow.cpp
    src/sysupdate.cpp
    src/util.h
    ${STORE_EMBEDDED}
)
target_include_directories(lirio-appstore PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(lirio-appstore PRIVATE Cutefish::Toolkit ZLIB::ZLIB)

install(TARGETS lirio-appstore RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
cutefish_add_translations(lirio-appstore
    SOURCES src
    DESKTOP_FILES data/lirio-appstore.desktop
)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/lirio-appstore.desktop
        DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES icons/lirio-appstore.svg
        DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)

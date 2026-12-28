# SPDX-License-Identifier: BSD-3-Clause

cmake_minimum_required(VERSION 3.16)

project(lirio-install-gui VERSION 0.9.5 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(GNUInstallDirs)

find_package(CutefishToolkit REQUIRED)

add_executable(lirio-install-gui
    src/main.cpp
    src/backend.cpp
    src/window.cpp
)
target_include_directories(lirio-install-gui PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(lirio-install-gui PRIVATE Cutefish::Toolkit)

install(TARGETS lirio-install-gui RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})

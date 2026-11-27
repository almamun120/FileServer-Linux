cmake_minimum_required(VERSION 3.16)
project(FileServer VERSION 1.0 LANGUAGES CXX)

set(APP_VERSION "1.0.0" CACHE STRING "Application version (the CI passes the release version)")
option(BUILD_GUI "Build the Qt desktop app" ON)
option(BUILD_CLI "Build the headless server (file-server-cli)" ON)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()
add_compile_options(-Wall)

include(GNUInstallDirs)

# ---- server core: no Qt, no third-party libraries ------------------------------------------
add_library(fscore STATIC
  src/core/util.cpp
  src/core/http.cpp
  src/core/zip.cpp
  src/core/platform.cpp
  src/core/fileservice.cpp)
target_include_directories(fscore PUBLIC src)
find_package(Threads REQUIRED)
target_link_libraries(fscore PUBLIC Threads::Threads)

if(BUILD_CLI)
  add_executable(file-server-cli tools/cli_main.cpp)
  target_link_libraries(file-server-cli PRIVATE fscore)
  install(TARGETS file-server-cli RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
endif()

# ---- Qt desktop app -------------------------------------------------------------------------
if(BUILD_GUI)
  find_package(Qt6 REQUIRED COMPONENTS Widgets Network)
  set(CMAKE_AUTOMOC ON)
  set(CMAKE_AUTORCC ON)

  include(FetchContent)
  FetchContent_Declare(qrcodegen
    GIT_REPOSITORY https://github.com/nayuki/QR-Code-generator.git
    GIT_TAG v1.8.0)
  FetchContent_MakeAvailable(qrcodegen)

  qt_add_executable(file-server
    src/gui/main.cpp
    src/gui/MainWindow.cpp
    src/gui/MainWindow.h
    src/gui/ServerController.cpp
    src/gui/ServerController.h
    ${qrcodegen_SOURCE_DIR}/cpp/qrcodegen.cpp
    resources/resources.qrc)
  target_include_directories(file-server PRIVATE ${qrcodegen_SOURCE_DIR}/cpp)
  target_compile_definitions(file-server PRIVATE APP_VERSION="${APP_VERSION}")
  target_link_libraries(file-server PRIVATE fscore Qt6::Widgets Qt6::Network)

  install(TARGETS file-server RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
  install(FILES packaging/file-server.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
  install(FILES resources/app.png
          DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/256x256/apps
          RENAME file-server.png)
endif()

# the web interface next to the program, so file-server-cli can find it
install(FILES web/index.html DESTINATION ${CMAKE_INSTALL_DATADIR}/file-server/web)

# ---- .deb package (Ubuntu, Linux Mint, Debian and other Debian-based systems) --------------------
#   cd build && cpack -G DEB
set(CPACK_GENERATOR "DEB")
set(CPACK_PACKAGING_INSTALL_PREFIX "/usr")
set(CPACK_PACKAGE_NAME "file-server")
set(CPACK_PACKAGE_VERSION "${APP_VERSION}")
set(CPACK_PACKAGE_CONTACT "File Server <noreply@example.com>")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "Share this computer's files with your phone or other devices over Wi-Fi")
set(CPACK_PACKAGE_DESCRIPTION "Browse, download, upload and manage this computer's files from any web browser on the same network. Includes a desktop app (file-server) and a headless server (file-server-cli).")
set(CPACK_DEBIAN_PACKAGE_SECTION "net")
set(CPACK_DEBIAN_PACKAGE_PRIORITY "optional")
set(CPACK_DEBIAN_PACKAGE_SHLIBDEPS ON)
set(CPACK_DEBIAN_FILE_NAME DEB-DEFAULT)
set(CPACK_DEBIAN_PACKAGE_RECOMMENDS "qt6-qpa-plugins, qt6-wayland, qt6-image-formats-plugins, pkexec | policykit-1")
include(CPack)

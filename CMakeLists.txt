cmake_minimum_required(VERSION 3.18)

project(morello C CXX)

# The version comes from the first entry of debian/changelog: 1.0.0, or 1.0.0~beta1 for 1.0.0-beta1
file(READ "${CMAKE_SOURCE_DIR}/debian/changelog" CHANGELOG)
if(NOT CHANGELOG MATCHES "^morello +\\(([0-9]+\\.[0-9]+\\.[0-9]+)(~(beta[0-9]+))?[-)]")
  message(FATAL_ERROR "No version in the first entry of debian/changelog")
endif()
set(CT_VERSION_NUMBERS "${CMAKE_MATCH_1}")
set(CT_VERSION "${CMAKE_MATCH_1}")
if(CMAKE_MATCH_3)
  string(APPEND CT_VERSION "-${CMAKE_MATCH_3}")
endif()
string(REPLACE "." "," CT_VERSION_WINDOWS "${CT_VERSION_NUMBERS}.0")
message(STATUS "Morello version ${CT_VERSION}")

option(USE_NCNN "Text recognition in images (OCR), with PaddleOCR, ncnn and OpenCV" OFF)
option(USE_NLS "Translations" ON)
option(BUILD_TESTING "Build the tests" ON)
option(WITH_ASAN "Build with AddressSanitizer" OFF)

if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR})

find_package(Qt6 6.4 REQUIRED COMPONENTS Core Gui Widgets Network Svg PrintSupport)
if(UNIX AND NOT APPLE)
  find_package(Qt6 6.4 REQUIRED COMPONENTS DBus)
endif()
if(USE_NLS)
  find_package(Qt6 6.4 REQUIRED COMPONENTS LinguistTools)
endif()
find_package(Threads REQUIRED)
find_package(PkgConfig REQUIRED)
if(APPLE)
  # The one of macOS does not read a file any more once another program has deleted or replaced it,
  # and the changes of the user could not be saved in another file
  execute_process(COMMAND brew --prefix sqlite OUTPUT_VARIABLE BREW_SQLITE OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
  if(BREW_SQLITE)
    set(ENV{PKG_CONFIG_PATH} "${BREW_SQLITE}/lib/pkgconfig:$ENV{PKG_CONFIG_PATH}")
  endif()
endif()
pkg_check_modules(SQLITE REQUIRED IMPORTED_TARGET sqlite3)
pkg_check_modules(LIBXML2 REQUIRED IMPORTED_TARGET libxml-2.0)
pkg_check_modules(UCHARDET REQUIRED IMPORTED_TARGET uchardet)
pkg_check_modules(PANGOCAIRO REQUIRED IMPORTED_TARGET cairo cairo-pdf pango pangocairo)
pkg_check_modules(HUNSPELL REQUIRED IMPORTED_TARGET hunspell)

include(GNUInstallDirs)
set(MORELLO_DATA_INSTALL "${CMAKE_INSTALL_DATADIR}/morello")

configure_file(${CMAKE_SOURCE_DIR}/config.h.cmake ${CMAKE_BINARY_DIR}/generated/config.h)
# for the installer of Windows
file(WRITE ${CMAKE_BINARY_DIR}/generated/version.iss "#define MyAppVersion \"${CT_VERSION}\"\n")

if(WITH_ASAN)
  add_compile_options(-fsanitize=address -fno-omit-frame-pointer -g)
  add_link_options(-fsanitize=address)
endif()

add_subdirectory(src)
if(USE_NLS)
  include(cmake/translations.cmake)
endif()

if(BUILD_TESTING)
  find_package(Qt6 6.4 REQUIRED COMPONENTS Test)
  enable_testing()
  add_subdirectory(tests)
endif()

include(cmake/install.cmake)

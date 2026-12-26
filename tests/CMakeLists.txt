set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
if(NOT EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/googletest/CMakeLists.txt)
  message(FATAL_ERROR "Run: git submodule update --init tests/googletest")
endif()
add_subdirectory(googletest EXCLUDE_FROM_ALL)
include(GoogleTest)

add_compile_options(-Wall -Wextra)

function(morello_tests target)
  add_executable(${target} ${ARGN})
  target_link_libraries(${target} PRIVATE gtest gmock)
  gtest_discover_tests(${target}
    WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
    DISCOVERY_MODE PRE_TEST
    PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endfunction()

# Without user interface
morello_tests(run_tests_core
  tests_core_main.cpp
  tests_xml.cpp
)
target_link_libraries(run_tests_core PRIVATE morello_core)

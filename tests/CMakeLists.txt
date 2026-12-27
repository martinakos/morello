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
  tests_document_model.cpp
  tests_node_content.cpp
  tests_delta_engine.cpp
  tests_crypto.cpp
  tests_filesystem.cpp
  tests_timeline.cpp
  tests_types.cpp
  tests_misc_utils.cpp
  tests_encoding.cpp
  tests_drawing.cpp
  tests_offsets.cpp
  tests_config.cpp
  tests_old_objects.cpp
  tests_table_ops.cpp
  tests_find.cpp
  tests_ocr.cpp
)
target_link_libraries(run_tests_core PRIVATE morello_core)

# With Qt Widgets, without the main window
morello_tests(run_tests_shared
  tests_shared_main.cpp
  tests_text_buffer.cpp
  tests_lists.cpp
  tests_html_parse.cpp
  tests_text_view.cpp
  tests_image.cpp
  tests_drawing_overlay.cpp
  tests_widget_timestamps.cpp
)
target_link_libraries(run_tests_shared PRIVATE morello_shared Qt6::Test)

# With the window of the program
morello_tests(run_tests_gui
  tests_gui_main.cpp
  tests_read_write.cpp
  tests_protected_area.cpp
  tests_command_undo_redo.cpp
  tests_command_gui_simulation.cpp
  tests_find_gui.cpp
  tests_preferences_gui.cpp
  tests_style_gui.cpp
  tests_tool_strip_gui.cpp
  tests_links_gui.cpp
  tests_reference.cpp
  tests_imports_gui.cpp
  tests_exports_gui.cpp
  tests_code_and_spelling.cpp
  tests_clipboard_gui.cpp
  tests_table_gui.cpp
  tests_drawing_gui.cpp
  tests_timeline_gui.cpp
  tests_agent_server.cpp
  tests_command_descriptions.cpp
)
target_link_libraries(run_tests_gui PRIVATE morello_shared Qt6::Test)

# In a program of its own: it measures times, and one test keeps the program on one processor core
if(USE_NCNN)
  morello_tests(run_tests_ocr
    tests_gui_main.cpp
    tests_ocr_gui.cpp
  )
  target_link_libraries(run_tests_ocr PRIVATE morello_shared Qt6::Test)
endif()

# The program itself, from its command line
find_package(Python3 COMPONENTS Interpreter)
if(Python3_FOUND)
  add_test(NAME cli_node_duplicate
           COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/test_cli_node_duplicate.py $<TARGET_FILE:morello>
                   ${CMAKE_CURRENT_SOURCE_DIR}/data/test_document.ctb)
  set_tests_properties(cli_node_duplicate PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
  # with a screen Qt has more options of its own
  find_program(XVFB_RUN xvfb-run)
  if(XVFB_RUN AND NOT WIN32 AND NOT APPLE)
    add_test(NAME cli_node_duplicate_x11
             COMMAND ${XVFB_RUN} -a ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/test_cli_node_duplicate.py
                     $<TARGET_FILE:morello> ${CMAKE_CURRENT_SOURCE_DIR}/data/test_document.ctb)
    set_tests_properties(cli_node_duplicate_x11 PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=xcb")
  endif()
endif()

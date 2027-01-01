add_compile_options(-Wall -Wextra -Wuninitialized)
if(CMAKE_CXX_COMPILER_ID MATCHES "Clang")
  add_compile_options(-Wthread-safety)
endif()

set(CMAKE_AUTOMOC ON)

# No user interface: only QtCore and QtNetwork
add_library(morello_core STATIC
  ct_logging.cc
  ct_xml.cc
  ct_base.cc
  ct_filesystem.cc
  ct_misc_utils.cc
  ct_node_content.cc
  ct_table_style.cc
  ct_table_ops.cc
  ct_find.cc
  ct_xml_helper.cc
  ct_document_model.cc
  ct_delta_engine.cc
  ct_content_edit.cc
  ct_timeline_grouping.cc
  ct_crypto.cc
  ct_command.cc
  ct_text_commands.cc
  ct_widget_commands.cc
  ct_node_commands.cc
  ct_timeline_storage.cc
  ct_json.cc
  ct_key_file.cc
  ct_theme.cc
  ct_config.cc
)
target_include_directories(morello_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_BINARY_DIR}/generated)
# signals.emit() of CtSignal needs the word "emit": Qt classes use Q_EMIT, Q_SIGNALS and Q_SLOTS
target_compile_definitions(morello_core PUBLIC QT_NO_KEYWORDS QT_DISABLE_DEPRECATED_UP_TO=0x060400)
target_link_libraries(morello_core PUBLIC Qt6::Core Qt6::Network Threads::Threads PkgConfig::SQLITE PRIVATE morello_aes PkgConfig::UCHARDET)
if(WIN32)
  target_link_libraries(morello_core PRIVATE bcrypt)
endif()

file(GLOB CT_ICONS RELATIVE ${CMAKE_SOURCE_DIR}/icons CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/icons/*.svg ${CMAKE_SOURCE_DIR}/icons/Breeze_Dark_icons/*.svg ${CMAKE_SOURCE_DIR}/icons/Strip/*.svg)
list(TRANSFORM CT_ICONS PREPEND ${CMAKE_SOURCE_DIR}/icons/ OUTPUT_VARIABLE CT_ICON_PATHS)

add_library(morello_shared STATIC
  ct_text_buffer.cc
  ct_text_iter_util.cc
  ct_headings.cc
  ct_buffer_converter.cc
  ct_list.cc
  ct_text_edit_session.cc
  ct_pixbuf.cc
  ct_image_xml.cc
  ct_icons.cc
  ct_open.cc
  ct_screen_scale.cc
  ct_style.cc
  ct_page_context.cc
  ct_object_host.cc
  ct_widgets.cc
  ct_table.cc
  ct_image.cc
  ct_image_crop.cc
  ct_text_view.cc
  ct_spell.cc
  ct_code_colours.cc
  ct_drawing.cc
  ct_actions_draw.cc
  ct_parser.cc
  ct_parser_html.cc
  ct_parser_md.cc
  ct_treestore.cc
  ct_tree_view.cc
  ct_storage_xml.cc
  ct_storage_sqlite.cc
  ct_storage_control.cc
  ct_protected_area.cc
  ct_command_bridge.cc
  ct_timeline_panel.cc
  ct_dialog_widgets.cc
  ct_dialogs_gen_purp.cc
  ct_dialogs_tree.cc
  ct_dialogs_link.cc
  ct_dialogs_find.cc
  ct_dialogs_anch_widg.cc
  ct_dialogs_palette.cc
  ct_dialogs_tags.cc
  ct_dialogs_about.cc
  ct_pref_dlg.cc
  ct_pref_dlg_format.cc
  ct_pref_dlg_menus.cc
  ct_pref_dlg_kb_shortcuts.cc
  ct_status_bar.cc
  ct_busy_window.cc
  ct_page_frame.cc
  ct_screen_page.cc
  ct_export2txt.cc
  ct_export2html.cc
  ct_clipboard.cc
  ct_imports.cc
  ct_menu.cc
  ct_tool_strip.cc
  ct_tool_strip_objects.cc
  ct_menu_actions.cc
  ct_actions.cc
  ct_actions_edit.cc
  ct_actions_find.cc
  ct_actions_others.cc
  ct_actions_table.cc
  ct_actions_file.cc
  ct_actions_tree.cc
  ct_actions_view.cc
  ct_actions_help.cc
  ct_actions_import.cc
  ct_actions_export.cc
  ct_export2pdf.cc
  ct_agent_server.cc
  ct_ocr.cc
  ct_actions_format.cc
  ct_main_win.cc
  ct_main_win_events.cc
  ct_main_win_file.cc
  ct_app.cc
  ct_single_instance.cc
)
target_link_libraries(morello_shared PUBLIC
  morello_core morello_ksh
  Qt6::Gui Qt6::Widgets Qt6::Svg Qt6::PrintSupport
  PkgConfig::SQLITE PkgConfig::LIBXML2 PkgConfig::UCHARDET PkgConfig::PANGOCAIRO PkgConfig::HUNSPELL
)
if(UNIX AND NOT APPLE)
  target_link_libraries(morello_shared PRIVATE Qt6::DBus)
endif()
if(USE_NCNN)
  target_compile_definitions(morello_shared PUBLIC HAVE_NCNN)
  target_link_libraries(morello_shared PRIVATE morello_paddleocr)
endif()

qt_add_resources(morello_shared morello_icons PREFIX /icons BASE ${CMAKE_SOURCE_DIR}/icons FILES ${CT_ICON_PATHS})
qt_add_resources(morello_shared morello_data PREFIX /data BASE ${CMAKE_SOURCE_DIR}/data FILES ${CMAKE_SOURCE_DIR}/data/emoji.txt)

add_executable(morello WIN32 ct_main.cc)
if(WIN32)
  # the icon and the version of the program file
  target_sources(morello PRIVATE ${CMAKE_SOURCE_DIR}/data/windows.rc)
  target_include_directories(morello PRIVATE ${CMAKE_SOURCE_DIR}/icons)
endif()
target_link_libraries(morello PRIVATE morello_shared)
# The packages of Debian and Ubuntu have a build type of their own, None. Only a debug build has the messages for developers
target_compile_definitions(morello PRIVATE $<$<CONFIG:Debug>:CT_DEBUG_BUILD>)

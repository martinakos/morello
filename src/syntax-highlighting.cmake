# KSyntaxHighlighting 5.115, for the "Highlight as Code" command. It is built from here
# instead of with its own CMake files, which need KDE build scripts that Debian 12 lacks.

set(KSH_DIR ${CMAKE_CURRENT_SOURCE_DIR}/syntax-highlighting)
set(KSH_BIN ${CMAKE_CURRENT_BINARY_DIR}/ksh)
if(NOT EXISTS ${KSH_DIR}/src/lib/repository.cpp)
  message(FATAL_ERROR "Run: git submodule update --init src/syntax-highlighting")
endif()
find_package(Perl REQUIRED)

file(MAKE_DIRECTORY ${KSH_BIN}/include ${KSH_BIN}/syntax)
file(CONFIGURE OUTPUT ${KSH_BIN}/include/ksyntaxhighlighting_export.h CONTENT "#pragma once
#define KSYNTAXHIGHLIGHTING_EXPORT
#define KSYNTAXHIGHLIGHTING_NO_EXPORT
#define KSYNTAXHIGHLIGHTING_DEPRECATED
#define KSYNTAXHIGHLIGHTING_DEPRECATED_VERSION(major, minor, text)
#define KSYNTAXHIGHLIGHTING_ENABLE_DEPRECATED_SINCE(major, minor) 1
#define KSYNTAXHIGHLIGHTING_BUILD_DEPRECATED_SINCE(major, minor) 1
")
file(CONFIGURE OUTPUT ${KSH_BIN}/include/ksyntaxhighlighting_logging.h CONTENT "#pragma once
#include <QLoggingCategory>
namespace KSyntaxHighlighting { Q_DECLARE_LOGGING_CATEGORY(Log) }
")
file(CONFIGURE OUTPUT ${KSH_BIN}/include/ksyntaxhighlighting_version.h CONTENT "#pragma once
#define SyntaxHighlighting_VERSION_STRING \"5.115.0\"
#define SyntaxHighlighting_VERSION_MAJOR 5
#define SyntaxHighlighting_VERSION_MINOR 115
#define SyntaxHighlighting_VERSION_PATCH 0
#define SyntaxHighlighting_VERSION ((5<<16)|(115<<8)|(0))
")
file(CONFIGURE OUTPUT ${KSH_BIN}/logging.cpp CONTENT "#include \"ksyntaxhighlighting_logging.h\"
namespace KSyntaxHighlighting { Q_LOGGING_CATEGORY(Log, \"kf.syntaxhighlighting\", QtWarningMsg) }
")

# Definitions made from others
set(KSH_GENERATED)
macro(ksh_generate generator target source)
  add_custom_command(
    OUTPUT ${KSH_BIN}/syntax/${target}
    COMMAND ${PERL_EXECUTABLE} ${KSH_DIR}/data/generators/${generator} ${KSH_DIR}/data/syntax/${source}
            ${KSH_BIN}/syntax/${target}
    DEPENDS ${KSH_DIR}/data/generators/${generator} ${KSH_DIR}/data/syntax/${source}
    VERBATIM)
  list(APPEND KSH_GENERATED ${KSH_BIN}/syntax/${target})
endmacro()
foreach(name javascript css html javascript-react typescript mustache)
  ksh_generate(generate-php.pl ${name}-php.xml ${name}.xml)
endforeach()
ksh_generate(generate-doxygenlua.pl doxygenlua.xml doxygen.xml)

file(GLOB KSH_DEFINITIONS ${KSH_DIR}/data/syntax/*.xml)
list(APPEND KSH_DEFINITIONS ${KSH_GENERATED})

set(SYNTAX_DATA_QRC_FILES_STRING)
foreach(definition ${KSH_DEFINITIONS})
  get_filename_component(name ${definition} NAME)
  string(APPEND SYNTAX_DATA_QRC_FILES_STRING "<file alias=\"${name}\">${definition}</file>\n")
endforeach()
set(CMAKE_CURRENT_BINARY_DIR_SAVED ${CMAKE_CURRENT_BINARY_DIR})
set(CMAKE_CURRENT_BINARY_DIR ${KSH_BIN})
configure_file(${KSH_DIR}/data/syntax-data.qrc.in ${KSH_BIN}/syntax-data.qrc @ONLY)
set(CMAKE_CURRENT_BINARY_DIR ${CMAKE_CURRENT_BINARY_DIR_SAVED})

add_executable(ksh_indexer ${KSH_DIR}/src/indexer/katehighlightingindexer.cpp
                           ${KSH_DIR}/src/lib/worddelimiters.cpp)
target_include_directories(ksh_indexer PRIVATE ${KSH_DIR}/src/lib)
target_link_libraries(ksh_indexer PRIVATE Qt6::Core)
set_target_properties(ksh_indexer PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${KSH_BIN})

add_custom_command(
  OUTPUT ${KSH_BIN}/index.katesyntax
  COMMAND ksh_indexer ${KSH_BIN}/index.katesyntax ${KSH_DIR}/data/schema/language.xsd ${KSH_BIN}/syntax-data.qrc
  DEPENDS ksh_indexer ${KSH_DEFINITIONS} ${KSH_BIN}/syntax-data.qrc
  VERBATIM)
add_custom_command(
  OUTPUT ${KSH_BIN}/qrc_syntax-data.cpp
  COMMAND Qt6::rcc --name syntax_data -o ${KSH_BIN}/qrc_syntax-data.cpp ${KSH_BIN}/syntax-data.qrc
  DEPENDS ${KSH_DEFINITIONS} ${KSH_BIN}/index.katesyntax
  VERBATIM)
add_custom_command(
  OUTPUT ${KSH_BIN}/qrc_theme-data.cpp
  COMMAND Qt6::rcc --name theme_data -o ${KSH_BIN}/qrc_theme-data.cpp ${KSH_DIR}/data/themes/theme-data.qrc
  DEPENDS ${KSH_DIR}/data/themes/theme-data.qrc
  VERBATIM)

add_library(morello_ksh STATIC
  ${KSH_DIR}/src/lib/abstracthighlighter.cpp
  ${KSH_DIR}/src/lib/context.cpp
  ${KSH_DIR}/src/lib/contextswitch.cpp
  ${KSH_DIR}/src/lib/definition.cpp
  ${KSH_DIR}/src/lib/foldingregion.cpp
  ${KSH_DIR}/src/lib/format.cpp
  ${KSH_DIR}/src/lib/highlightingdata.cpp
  ${KSH_DIR}/src/lib/keywordlist.cpp
  ${KSH_DIR}/src/lib/repository.cpp
  ${KSH_DIR}/src/lib/rule.cpp
  ${KSH_DIR}/src/lib/state.cpp
  ${KSH_DIR}/src/lib/theme.cpp
  ${KSH_DIR}/src/lib/themedata.cpp
  ${KSH_DIR}/src/lib/wildcardmatcher.cpp
  ${KSH_DIR}/src/lib/worddelimiters.cpp
  ${KSH_BIN}/logging.cpp
  ${KSH_BIN}/qrc_syntax-data.cpp
  ${KSH_BIN}/qrc_theme-data.cpp)
set_target_properties(morello_ksh PROPERTIES AUTOMOC ON)
target_include_directories(morello_ksh SYSTEM PUBLIC ${KSH_DIR}/src/lib ${KSH_BIN}/include)
target_link_libraries(morello_ksh PUBLIC Qt6::Gui)
target_compile_definitions(morello_ksh PRIVATE QT_USE_QSTRINGBUILDER HAS_SYNTAX_RESOURCE)
target_compile_options(morello_ksh PRIVATE -w)
target_compile_options(ksh_indexer PRIVATE -w)

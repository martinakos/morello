#pragma once

/* Name inside the files and in the clipboard. The documents are shared with cherrytree-docmodel */
#define PACKAGE_NAME "cherrytree"

/* Name shown to the user */
#define PACKAGE_TITLE "Morello"

/* Name of the program, its icon and its folders */
#define PACKAGE_BIN_NAME "morello"

/* Application ID, name of the .desktop file */
#define PACKAGE_APP_ID "io.github.martinakos.morello"

#define PACKAGE_VERSION "${CT_VERSION}"
#define PACKAGE_VERSION_WINDOWS ${CT_VERSION_WINDOWS}
#define PACKAGE_VERSION_WINDOWS_STR "${CT_VERSION}.0"

/* Folder of the installed data files */
#define MORELLO_DATADIR "${CMAKE_INSTALL_PREFIX}/${MORELLO_DATA_INSTALL}"

/* Folder with the root CMakeLists.txt, and build folder */
#define _CMAKE_SOURCE_DIR "${CMAKE_SOURCE_DIR}"
#define _CMAKE_BINARY_DIR "${CMAKE_BINARY_DIR}"

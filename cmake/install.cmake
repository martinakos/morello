# What "cmake --install" copies

install(TARGETS morello RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})

if(UNIX AND NOT APPLE)
  install(FILES data/io.github.martinakos.morello.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
  install(FILES data/io.github.martinakos.morello.metainfo.xml DESTINATION ${CMAKE_INSTALL_DATADIR}/metainfo)
  install(FILES icons/morello.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps
          RENAME io.github.martinakos.morello.svg)
  install(FILES data/morello.1 DESTINATION ${CMAKE_INSTALL_MANDIR}/man1)
endif()

install(FILES data/script3.js data/styles5.css data/user-style.xml DESTINATION ${MORELLO_DATA_INSTALL}/data)
install(DIRECTORY data/agent DESTINATION ${MORELLO_DATA_INSTALL}/data)
install(DIRECTORY icons/ DESTINATION ${MORELLO_DATA_INSTALL}/icons
        FILES_MATCHING PATTERN "*.svg" PATTERN "*.png")
if(USE_NCNN)
  install(DIRECTORY data/ocr_models DESTINATION ${MORELLO_DATA_INSTALL}/data)
endif()
if(WIN32 OR APPLE)
  install(DIRECTORY hunspell DESTINATION ${MORELLO_DATA_INSTALL})
endif()
if(USE_NLS)
  install(FILES ${QM_FILES} DESTINATION ${MORELLO_DATA_INSTALL}/translations)
endif()

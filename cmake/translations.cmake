# The translations are the .po files; the program reads the .qm files made from them here.
# Texts marked as fuzzy are left out
file(GLOB PO_FILES CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/po/*.po)
set(MORELLO_TRANSLATIONS_DIR ${CMAKE_BINARY_DIR}/translations)
file(MAKE_DIRECTORY ${MORELLO_TRANSLATIONS_DIR})
set(QM_FILES)
foreach(po ${PO_FILES})
  get_filename_component(lang ${po} NAME_WE)
  set(ts ${CMAKE_CURRENT_BINARY_DIR}/ts/${lang}.ts)
  set(qm ${MORELLO_TRANSLATIONS_DIR}/morello_${lang}.qm)
  add_custom_command(
    OUTPUT ${qm}
    COMMAND ${CMAKE_COMMAND} -E make_directory ${CMAKE_CURRENT_BINARY_DIR}/ts
    COMMAND Qt6::lconvert -if po -i ${po} -of ts -o ${ts} -target-language ${lang}
    COMMAND Qt6::lrelease -silent -nounfinished ${ts} -qm ${qm}
    DEPENDS ${po}
    VERBATIM)
  list(APPEND QM_FILES ${qm})
endforeach()
add_custom_target(translations ALL DEPENDS ${QM_FILES})

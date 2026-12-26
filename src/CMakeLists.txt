# AES-256 and SHA-256, from 7-Zip. Qt has no AES, and its SHA-256 is slow for deriving a key from a password
add_library(morello_aes STATIC aes/Aes.c aes/Sha256.c aes/CpuArch.c)
target_include_directories(morello_aes SYSTEM PUBLIC aes)
# without this, opening a password protected area takes seconds in a debug build
target_compile_options(morello_aes PRIVATE $<$<CONFIG:Debug>:-O2>)

include(syntax-highlighting.cmake)
if(USE_NCNN)
  include(ocr.cmake)
endif()

add_subdirectory(ct)

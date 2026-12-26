# AES-256, from 7-Zip. Qt has no AES
add_library(morello_aes STATIC aes/Aes.c aes/CpuArch.c)
target_include_directories(morello_aes SYSTEM PUBLIC aes)

include(syntax-highlighting.cmake)

add_subdirectory(ct)

# Text recognition in images: ncnn and PaddleOCR from their submodules, OpenCV and OpenMP of the system
foreach(OCR_SOURCE ncnn paddleocr_ncnn)
  if(NOT EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/${OCR_SOURCE}/CMakeLists.txt)
    message(FATAL_ERROR "Run: git submodule update --init src/ncnn src/paddleocr_ncnn")
  endif()
endforeach()

foreach(OCR_OPTION NCNN_BUILD_EXAMPLES NCNN_BUILD_TOOLS NCNN_BUILD_BENCHMARK NCNN_BUILD_TESTS NCNN_INSTALL_SDK)
  set(${OCR_OPTION} OFF CACHE BOOL "" FORCE)
endforeach()
add_subdirectory(ncnn ${CMAKE_BINARY_DIR}/ncnn EXCLUDE_FROM_ALL)
if(MINGW)
  # On 64-bit Windows GCC does not align the stack for the AVX registers (GCC bug 54412):
  # without the aligned moves the code for the processors with AVX does not crash
  target_compile_options(ncnn PRIVATE -Wa,-muse-unaligned-vector-move)
endif()

find_package(OpenCV REQUIRED COMPONENTS core imgproc)
if(NOT OpenCV_VERSION VERSION_LESS 5)
  # part of imgproc before
  find_package(OpenCV REQUIRED COMPONENTS core imgproc geometry)
endif()
find_package(OpenMP REQUIRED)

set(PADDLEOCR_DIR ${CMAKE_CURRENT_SOURCE_DIR}/paddleocr_ncnn/src)
add_library(morello_paddleocr STATIC
  ${PADDLEOCR_DIR}/db_net.cpp
  ${PADDLEOCR_DIR}/angle_net.cpp
  ${PADDLEOCR_DIR}/crnn_net.cpp
  ${PADDLEOCR_DIR}/ocr_engine.cpp
  ${PADDLEOCR_DIR}/utils.cpp
  ${PADDLEOCR_DIR}/3rdparty/clipper2/clipper.engine.cpp
  ${PADDLEOCR_DIR}/3rdparty/clipper2/clipper.offset.cpp
  ${PADDLEOCR_DIR}/3rdparty/clipper2/clipper.rectclip.cpp
)
target_include_directories(morello_paddleocr SYSTEM PUBLIC ${PADDLEOCR_DIR} ${PADDLEOCR_DIR}/3rdparty ${OpenCV_INCLUDE_DIRS})
# PaddleOCR can write its steps as image files, which Morello does not use. This header takes the place
# of the one of OpenCV, whose module for image files needs many other libraries
set(OPENCV_COMPAT_DIR ${CMAKE_BINARY_DIR}/opencv_compat)
file(WRITE ${OPENCV_COMPAT_DIR}/opencv2/imgcodecs.hpp "#pragma once
#include <opencv2/core.hpp>
namespace cv { inline bool imwrite(const String&, InputArray) { return false; } }
")
if(OpenCV_VERSION VERSION_LESS 4.7)
  # PaddleOCR includes this header, which was part of matx.hpp in these versions
  file(WRITE ${OPENCV_COMPAT_DIR}/opencv2/core/matx.inl.hpp "#pragma once\n")
endif()
target_include_directories(morello_paddleocr SYSTEM BEFORE PRIVATE ${OPENCV_COMPAT_DIR})
if(NOT OpenCV_VERSION VERSION_LESS 5)
  target_compile_options(morello_paddleocr PRIVATE -include opencv2/geometry.hpp)
endif()
target_link_libraries(morello_paddleocr PUBLIC ncnn ${OpenCV_LIBS} OpenMP::OpenMP_CXX)

# without optimisation, reading an image takes seconds: optimise these libraries in a debug build too
foreach(OCR_LIB ncnn morello_paddleocr)
  target_compile_options(${OCR_LIB} PRIVATE -w $<$<CONFIG:Debug>:-O3>)
endforeach()

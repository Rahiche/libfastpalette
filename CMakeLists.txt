cmake_minimum_required(VERSION 3.16)
project(fastpalette VERSION 0.2.0 LANGUAGES C)

set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

option(FP_NO_PTHREADS "Disable pthread SyncDC-JPEG parallel decoder (freestanding/embedded)" OFF)
option(FP_BUILD_TESTS "Build C99 unit tests" ON)

set(FP_SOURCES
  src/fast_palette.c
  src/fp_quantize.c
  src/fp_oklab_pca.c
  src/fp_jpeg.c
  src/fp_syncdc.c
  src/fp_png.c
  src/fp_extra_formats.c
  src/fp_ambil1.c
)

add_library(fastpalette SHARED ${FP_SOURCES})
add_library(fastpalette_static STATIC ${FP_SOURCES})

foreach(tgt fastpalette fastpalette_static)
  target_include_directories(${tgt}
    PUBLIC
      $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
      $<INSTALL_INTERFACE:include>
    PRIVATE
      ${CMAKE_CURRENT_SOURCE_DIR}/src
  )
  if(FP_NO_PTHREADS)
    target_compile_definitions(${tgt} PRIVATE FP_NO_PTHREADS=1)
  elseif(NOT WIN32)
    find_package(Threads REQUIRED)
    target_link_libraries(${tgt} PRIVATE Threads::Threads)
  endif()
  if(UNIX)
    target_link_libraries(${tgt} PRIVATE m)
  endif()
endforeach()

if(FP_BUILD_TESTS)
  enable_testing()
  add_executable(test_core tests/test_core.c)
  target_link_libraries(test_core PRIVATE fastpalette_static)
  target_include_directories(test_core PRIVATE src)
  if(FP_NO_PTHREADS)
    target_compile_definitions(test_core PRIVATE FP_NO_PTHREADS=1)
  endif()
  add_test(NAME test_core COMMAND test_core WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
endif()

install(TARGETS fastpalette fastpalette_static
  ARCHIVE DESTINATION lib
  LIBRARY DESTINATION lib
  RUNTIME DESTINATION bin
)
install(FILES include/fast_palette.h DESTINATION include)

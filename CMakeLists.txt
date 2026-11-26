cmake_minimum_required(VERSION 3.20)
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/package/manifest.json" PZH_MANIFEST)
string(JSON PZH_VERSION GET "${PZH_MANIFEST}" version_number)
project(PrimordialisZH VERSION ${PZH_VERSION} LANGUAGES CXX)

if(NOT CMAKE_CONFIGURATION_TYPES AND NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()
include(CTest)
option(PZH_BUILD_TOOLS "Build charset and font inspection tools" ON)

add_library(zh_runtime STATIC
  src/charset.cpp
  src/glyph_map.cpp
  src/legacy_glyph_tokens.cpp
  src/font_atlas.cpp
  src/runtime_helpers.cpp
  src/stb_truetype_impl.cpp
  src/translation_table.cpp
)
target_compile_features(zh_runtime PUBLIC cxx_std_20)
target_include_directories(zh_runtime PUBLIC src)
target_include_directories(zh_runtime SYSTEM PUBLIC third_party/stb)

add_library(PrimordialisZH SHARED src/primordialis_zh.cpp)
target_compile_features(PrimordialisZH PRIVATE cxx_std_20)
target_include_directories(PrimordialisZH PRIVATE third_party/Plasmid)
target_include_directories(PrimordialisZH SYSTEM PRIVATE third_party/stb)
target_link_libraries(PrimordialisZH PRIVATE zh_runtime user32 opengl32)
target_compile_definitions(PrimordialisZH PRIVATE PZH_VERSION=${PZH_VERSION})
set_target_properties(PrimordialisZH PROPERTIES PREFIX "")

if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
  foreach(target zh_runtime PrimordialisZH)
    target_compile_options(${target} PRIVATE -Wall -Wextra)
  endforeach()
  target_compile_options(PrimordialisZH PRIVATE $<$<CONFIG:Release>:-O2> $<$<CONFIG:Release>:-DNDEBUG>)
  target_link_options(PrimordialisZH PRIVATE -static -static-libgcc -static-libstdc++
      $<$<CONFIG:Release>:-s>)
endif()

if(PZH_BUILD_TOOLS)
  add_executable(charset_scan tools/charset_scan.cpp)
  target_link_libraries(charset_scan PRIVATE zh_runtime)
  add_executable(font_probe tools/font_probe.cpp)
  target_link_libraries(font_probe PRIVATE zh_runtime)
endif()

if(BUILD_TESTING)
  foreach(test_name charset_test glyph_map_test legacy_glyph_tokens_test
                     font_atlas_test translation_table_test game_text_model_test
                     runtime_helpers_test)
    add_executable(${test_name} tests/${test_name}.cpp)
    target_link_libraries(${test_name} PRIVATE zh_runtime)
    add_test(NAME ${test_name} COMMAND ${test_name})
  endforeach()
endif()

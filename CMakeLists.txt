cmake_minimum_required(VERSION 3.28...3.30)

include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/common/bootstrap.cmake" NO_POLICY_SCOPE)

project(${_name} VERSION ${_version})

include(compilerconfig)
include(defaults)
include(helpers)

add_library(${CMAKE_PROJECT_NAME} MODULE)

if(NOT TARGET OBS::libobs)
  find_package(libobs REQUIRED)
endif()
target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE OBS::libobs)

find_package(exiv2 CONFIG REQUIRED)
if(exiv2_VERSION VERSION_LESS 0.28)
  message(FATAL_ERROR "Slideshow Caption requires Exiv2 0.28 or newer.")
endif()
find_package(PCRE2 CONFIG QUIET COMPONENTS 8BIT)
if(NOT TARGET PCRE2::8BIT)
  find_package(PkgConfig REQUIRED)
  pkg_check_modules(PCRE2 REQUIRED IMPORTED_TARGET libpcre2-8)
  add_library(PCRE2::8BIT ALIAS PkgConfig::PCRE2)
endif()

target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE Exiv2::exiv2lib PCRE2::8BIT)
target_compile_definitions(${CMAKE_PROJECT_NAME} PRIVATE PCRE2_CODE_UNIT_WIDTH=8)
target_sources(${CMAKE_PROJECT_NAME} PRIVATE src/plugin-main.c src/slideshow-caption.cpp src/caption-content.cpp)

set_target_properties_plugin(${CMAKE_PROJECT_NAME} PROPERTIES OUTPUT_NAME ${_name})

# OBS takes the name and version shown in its Plugin Manager from this file.
configure_file(cmake/manifest.json.in "${CMAKE_CURRENT_BINARY_DIR}/manifest.json" @ONLY)
install(FILES "${CMAKE_CURRENT_BINARY_DIR}/manifest.json" DESTINATION "${CMAKE_PROJECT_NAME}/data")

enable_testing()
add_executable(caption-content-test tests/caption-content-test.cpp src/caption-content.cpp)
target_include_directories(caption-content-test PRIVATE src)
target_link_libraries(caption-content-test PRIVATE Exiv2::exiv2lib PCRE2::8BIT)
target_compile_definitions(caption-content-test PRIVATE PCRE2_CODE_UNIT_WIDTH=8)
add_test(NAME caption-content COMMAND caption-content-test)

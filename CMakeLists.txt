cmake_minimum_required(VERSION 3.16)
project(FlyEmu CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

if(WIN32)
  # use the bundled SDL3 that matches the compiler (64 or 32 bit): just the DLL and its import library
  if(CMAKE_SIZEOF_VOID_P EQUAL 8)
    set(SDL_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/third_party/SDL3/x86_64-w64-mingw32")
  else()
    set(SDL_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/third_party/SDL3/i686-w64-mingw32")
  endif()
  add_library(SDL3::SDL3 SHARED IMPORTED)
  set_target_properties(SDL3::SDL3 PROPERTIES
    IMPORTED_LOCATION "${SDL_ROOT}/bin/SDL3.dll"
    IMPORTED_IMPLIB "${SDL_ROOT}/lib/libSDL3.dll.a"
    INTERFACE_INCLUDE_DIRECTORIES "${SDL_ROOT}/include")
else()
  find_package(SDL3 REQUIRED CONFIG)
  find_package(Threads REQUIRED)
endif()

add_executable(flyemu src/main.cpp)
target_link_libraries(flyemu PRIVATE SDL3::SDL3)
if(WIN32)
  set_target_properties(flyemu PROPERTIES WIN32_EXECUTABLE TRUE)
  target_link_libraries(flyemu PRIVATE ws2_32 iphlpapi winhttp wlanapi)
  target_link_options(flyemu PRIVATE -static)   # no MinGW runtime DLLs needed
endif()

add_custom_command(TARGET flyemu POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:SDL3::SDL3> $<TARGET_FILE_DIR:flyemu>
  COMMAND ${CMAKE_COMMAND} -E copy_if_different ${CMAKE_CURRENT_SOURCE_DIR}/image/flyos.bin $<TARGET_FILE_DIR:flyemu>
  COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_CURRENT_SOURCE_DIR}/fonts $<TARGET_FILE_DIR:flyemu>/fonts)

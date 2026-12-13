# CMakeLists.txt
# Builds "boot" binary — boot.img unpacker/packer
# Links: zlib, lz4, lzma, bz2
# Sources: all .cc under src/

cmake_minimum_required(VERSION 3.16)
project(boot CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

file(GLOB SOURCES "src/*.cc")

add_executable(boot ${SOURCES})

find_package(ZLIB REQUIRED)
find_package(LibLZMA REQUIRED)
find_package(BZip2 REQUIRED)
find_package(PkgConfig REQUIRED)
pkg_check_modules(LZ4 REQUIRED liblz4)

target_include_directories(boot PRIVATE src)
target_include_directories(boot PRIVATE ${LZ4_INCLUDE_DIRS})
target_link_libraries(boot PRIVATE ZLIB::ZLIB LibLZMA::LibLZMA BZip2::BZip2 ${LZ4_LIBRARIES})
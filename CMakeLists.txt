cmake_minimum_required(VERSION 4.3.3)
project(CPE101 C)

set(CMAKE_C_STANDARD 99)

file(GLOB SRC src/*.c)
add_executable(CPE101 ${SRC})
target_include_directories(CPE101 PRIVATE include)

if (WIN32)
    target_link_libraries(CPE101 ws2_32)
endif()

if(NOT WIN32)
    target_link_libraries(CPE101 m)
endif()

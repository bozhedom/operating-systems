cmake_minimum_required(VERSION 3.15)
project(udp_dns CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(MSVC)
    add_compile_options(/W4)
else()
    add_compile_options(-Wall -Wextra -pedantic)
endif()

add_executable(server server.cpp)
add_executable(client client.cpp)

if(WIN32)
    target_link_libraries(server ws2_32)
    target_link_libraries(client ws2_32)
endif()

configure_file(${CMAKE_SOURCE_DIR}/dns_records.txt
               ${CMAKE_BINARY_DIR}/dns_records.txt COPYONLY)

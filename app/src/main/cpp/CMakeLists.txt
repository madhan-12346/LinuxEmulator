cmake_minimum_required(VERSION 3.22.1)
project("linuxemulator")

add_library(
    linuxemulator
    SHARED
    native-lib.cpp
    iso9660.cpp
    emulator_core.cpp
)

find_library(log-lib log)

target_link_libraries(
    linuxemulator
    ${log-lib}
)

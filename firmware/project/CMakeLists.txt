# The following lines of boilerplate have to be in your project's
# CMakeLists in this exact order for cmake to work correctly
cmake_minimum_required(VERSION 3.5)



include($ENV{ARMINO_TOOLS_PATH}/build_tools/cmake/project.cmake)
project(app)

# R0.13 can open a FAT32 short alias but discards Chinese display names
# during enumeration. Add one read-only entry point in the AP build.
if(TARGET __armino_fatfs AND TARGET __armino_ap)
    get_target_property(fat_src __armino_fatfs SOURCES)
    list(FILTER fat_src EXCLUDE REGEX "(^|/)ff[.]c$")
    configure_file("${CMAKE_CURRENT_SOURCE_DIR}/ap/reader/fat_names.c.in"
                   "${CMAKE_CURRENT_BINARY_DIR}/ink_directory.c" COPYONLY)
    list(APPEND fat_src "${CMAKE_CURRENT_BINARY_DIR}/ink_directory.c")
    set_property(TARGET __armino_fatfs PROPERTY SOURCES "${fat_src}")
endif()

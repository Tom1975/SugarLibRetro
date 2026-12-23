cmake_minimum_required(VERSION 3.16)

project(SugarLibRetro LANGUAGES CXX C)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# The core is a shared library : every static library linked into it must be position independent
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

# The core writes the CPC key matrix itself : the host scancode tables of CPCCore (Keyboards/) are not used
set(CPCCORE_NO_HOST_KEYBOARD ON CACHE BOOL "" FORCE)
set(GENERATE_UNITTESTS OFF CACHE BOOL "" FORCE)
set(GENERATE_BENCHMARK OFF CACHE BOOL "" FORCE)

add_subdirectory(CPCCore)
add_subdirectory(SugarLibRetro)

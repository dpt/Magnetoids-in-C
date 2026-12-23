# CMakeLists.txt
#
# Magnetoids in C: the engine, an SDL3 host and the tests.
#
#   cmake -B build && cmake --build build && ctest --test-dir build
#
# vim: sw=2 ts=8 et

cmake_minimum_required(VERSION 3.20)
project(Magnetoids VERSION 0.1.0 LANGUAGES C)

set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

find_library(MATH_LIBRARY m)

# The tests and Memory.h check with assert(), so keep assertions enabled in
# every config.
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE RelWithDebInfo CACHE STRING "" FORCE)
endif()

if(MSVC)
  add_compile_options(/W4 /UNDEBUG)
else()
  add_compile_options(-Wall -Wextra -pedantic -fwrapv -fno-common -UNDEBUG)
  set(CMAKE_C_FLAGS_RELWITHDEBINFO "-O2 -g" CACHE STRING "" FORCE)
  add_compile_options($<$<CONFIG:Debug>:-fsanitize=address,undefined>)
  add_link_options($<$<CONFIG:Debug>:-fsanitize=address,undefined>)
endif()

# The game engine. It reads its data from the original Proggy file at run
# time; none of the game's data is built in.
add_library(MagnetoidsLib STATIC
  libraries/Magnetoids/Engine/Create.c
  libraries/Magnetoids/Engine/DSymphony.c
  libraries/Magnetoids/Engine/Float.h
  libraries/Magnetoids/Engine/Internal.h
  libraries/Magnetoids/Engine/Main.c
  libraries/Magnetoids/Engine/Memory.h
  libraries/Magnetoids/Engine/Os.c
  libraries/Magnetoids/Engine/Os.h
  libraries/Magnetoids/Engine/State.h
  libraries/Magnetoids/Engine/Workspace.c
  libraries/Magnetoids/Engine/Workspace.h)
target_include_directories(MagnetoidsLib PUBLIC include)

# The SDL3 host. Without SDL3 only the engine and the tests are built.
find_package(SDL3 CONFIG)
if(SDL3_FOUND)
  add_executable(magnetoids apps/sdl3/Main.c)
  target_link_libraries(magnetoids PRIVATE MagnetoidsLib SDL3::SDL3)
else()
  message(WARNING "SDL3 not found: the magnetoids host will not be built")
endif()

# Checks of the software floating point against hand-worked results.
enable_testing()
add_executable(FloatTest tests/FloatTest.c)
target_include_directories(FloatTest PRIVATE include libraries/Magnetoids/Engine)
add_test(NAME FloatTest COMMAND FloatTest)

# The title tune, headless, for each game. They need the user's Proggy as
# proggy.bin and Maincode as full/maincode.bin in the source folder, and
# are skipped without them.
add_executable(SoundTest tests/SoundTest.c)
target_link_libraries(SoundTest PRIVATE MagnetoidsLib)
if(MATH_LIBRARY)
  target_link_libraries(SoundTest PRIVATE ${MATH_LIBRARY})
endif()
add_test(NAME SoundTest
         COMMAND SoundTest ${CMAKE_SOURCE_DIR}/proggy.bin)
add_test(NAME SoundTestFull
         COMMAND SoundTest ${CMAKE_SOURCE_DIR}/full/maincode.bin)

# A game of the full game, headless: start, end with a high score, type a
# name. It needs full/maincode.bin, and is skipped without it.
add_executable(PlayTest tests/PlayTest.c)
target_include_directories(PlayTest PRIVATE libraries/Magnetoids/Engine)
target_link_libraries(PlayTest PRIVATE MagnetoidsLib)
add_test(NAME PlayTest
         COMMAND PlayTest ${CMAKE_SOURCE_DIR}/full/maincode.bin)
add_test(NAME PlayTestLevel
         COMMAND PlayTest ${CMAKE_SOURCE_DIR}/full/maincode.bin 2)

# The full game's cheat, level skip, fighters and drone, headless. It needs
# full/maincode.bin, and is skipped without it.
add_executable(DroneTest tests/DroneTest.c)
target_include_directories(DroneTest PRIVATE libraries/Magnetoids/Engine)
target_link_libraries(DroneTest PRIVATE MagnetoidsLib)
add_test(NAME DroneTest
         COMMAND DroneTest ${CMAKE_SOURCE_DIR}/full/maincode.bin)
set_tests_properties(SoundTest SoundTestFull PlayTest PlayTestLevel DroneTest
                     PROPERTIES SKIP_RETURN_CODE 77)

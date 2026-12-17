cmake_minimum_required(VERSION 3.16)
project(ecc_ram_c C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

add_compile_options(-Wall -Wextra -Wpedantic -Werror)

add_library(ecc_ram src/ecc_ram.c)
target_include_directories(ecc_ram PUBLIC include)

add_executable(ecc-ram src/main.c)
target_link_libraries(ecc-ram PRIVATE ecc_ram)

enable_testing()
add_executable(test_ecc_ram tests/test_ecc_ram.c)
target_link_libraries(test_ecc_ram PRIVATE ecc_ram)
add_test(NAME ecc_ram_unit_tests COMMAND test_ecc_ram)

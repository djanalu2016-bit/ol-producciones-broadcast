cmake_minimum_required(VERSION 3.16)
project(OlProducciones CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
add_subdirectory(libolp)
add_subdirectory(apps/broadcast)
# Pruebas de lógica sin dispositivo ni ventana (se pueden ejecutar con wine o en Windows).
add_executable(olp_pruebas WIN32 EXCLUDE_FROM_ALL tests/pruebas.cpp)
target_link_libraries(olp_pruebas PRIVATE olp -municode)

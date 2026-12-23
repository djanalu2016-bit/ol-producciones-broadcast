cmake_minimum_required(VERSION 3.16)
project(OlProducciones C CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
add_subdirectory(libolp)
add_subdirectory(apps/nucleo)
# Las aplicaciones con ventanas son de Windows por ahora (controles nativos).
if(WIN32)
  add_subdirectory(apps/broadcast)
  add_subdirectory(apps/radios)
  add_subdirectory(apps/tv)
endif()
# Pruebas de lógica sin dispositivo ni ventana.
if(WIN32)
  add_executable(olp_pruebas WIN32 EXCLUDE_FROM_ALL tests/pruebas.cpp)
  target_link_libraries(olp_pruebas PRIVATE olp -municode)
else()
  add_executable(olp_pruebas tests/pruebas.cpp)
  target_link_libraries(olp_pruebas PRIVATE olp)
endif()

# Pruebas de los módulos que se comparten con el motor del panel (mezcla, sonoridad, lista).
# Son de consola y corren igual en Linux y en Windows.
foreach(modulo mezcla sonoridad lista aire usuarios config ajustes_1051)
  add_executable(olp_pruebas_${modulo} tests/${modulo}_pruebas.cpp)
  target_link_libraries(olp_pruebas_${modulo} PRIVATE olp)
endforeach()

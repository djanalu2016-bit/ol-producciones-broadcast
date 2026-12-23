set(OLP_FUENTES src/json.cpp src/config.cpp src/audio_engine.cpp src/updater.cpp src/a11y.cpp src/http.cpp src/voz.cpp src/salida.cpp src/decodificador.cpp src/codificador.cpp src/emision.cpp src/mezcla.cpp src/sonoridad.cpp src/lista.cpp src/config_json.cpp src/aire.cpp src/usuarios.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../third_party/minimp3_wrapper.c
    ${CMAKE_CURRENT_SOURCE_DIR}/../third_party/stb_vorbis_wrapper.c)
add_library(olp STATIC ${OLP_FUENTES})
target_include_directories(olp PUBLIC include)
target_include_directories(olp PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../third_party)
if(WIN32)
  target_compile_definitions(olp PUBLIC UNICODE _UNICODE WIN32_LEAN_AND_MEAN)
  target_link_libraries(olp PUBLIC user32 gdi32 comctl32 ole32 oleacc oleaut32 uuid winmm shell32 wininet uiautomationcore ws2_32 crypt32)
else()
  # Linux: sin bibliotecas externas. El sonido y la accesibilidad se agregan en la capa de plataforma.
  find_package(Threads REQUIRED)
  target_link_libraries(olp PUBLIC Threads::Threads ${CMAKE_DL_LIBS})
endif()

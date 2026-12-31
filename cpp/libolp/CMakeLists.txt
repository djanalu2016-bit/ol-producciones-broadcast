set(OLP_FUENTES src/registro.cpp src/json.cpp src/config.cpp src/audio_engine.cpp src/updater.cpp src/a11y.cpp src/http.cpp src/voz.cpp src/salida.cpp src/decodificador.cpp src/codificador.cpp src/emision.cpp src/mezcla.cpp src/sonoridad.cpp src/lista.cpp src/config_json.cpp src/lector_flujo.cpp src/flujo_http.cpp src/retransmision.cpp src/aire.cpp src/usuarios.cpp src/puente.cpp src/servidor_directo.cpp src/receptor_directo.cpp src/multibanda.cpp src/multibanda_motor.cpp src/planificador.cpp src/programacion_motor.cpp src/presentador_motor.cpp src/locuciones_horarias_motor.cpp src/reloj_ntp_motor.cpp src/sonda_medios.cpp src/sonda_medios_motor.cpp src/servidor_integrado.cpp src/servidor_integrado_motor.cpp src/efectos_canal.cpp src/efectos_canal_motor.cpp src/procesador_ruben.cpp src/aire_ruben.cpp src/emisor_ruben.cpp src/gestor_encoders.cpp src/audio_waveout.cpp src/reproductor_ruben.cpp src/ruben/bus.cpp src/ruben/mixer.cpp src/ruben/cycle_driver.cpp src/ruben/deck_player.cpp src/ruben/encoder_session.cpp src/ruben/srb_session.cpp src/ruben/remote_mix.cpp src/ruben/remote_router.cpp src/ruben/chain_clock.cpp src/ruben/ddns.cpp src/ruben/engine.cpp src/ruben/vst_orchestrator.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../third_party/minimp3_wrapper.c
    ${CMAKE_CURRENT_SOURCE_DIR}/../third_party/stb_vorbis_wrapper.c)
add_library(olp STATIC ${OLP_FUENTES})
target_include_directories(olp PUBLIC include)
target_include_directories(olp PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../third_party)
if(WIN32)
  target_compile_definitions(olp PUBLIC UNICODE _UNICODE WIN32_LEAN_AND_MEAN)
  target_link_libraries(olp PUBLIC user32 gdi32 comctl32 ole32 oleacc oleaut32 uuid winmm shell32 wininet uiautomationcore ws2_32 crypt32 secur32 ncrypt)
else()
  # Linux: sin bibliotecas externas. El sonido y la accesibilidad se agregan en la capa de plataforma.
  find_package(Threads REQUIRED)
  target_link_libraries(olp PUBLIC Threads::Threads ${CMAKE_DL_LIBS})
endif()

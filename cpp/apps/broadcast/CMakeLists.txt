set(WX_DIR "/tmp/wxpoc" CACHE PATH "wxWidgets compilado para Windows")
set(WX_LIB "${WX_DIR}/build-win/lib/clang_x64_lib")
add_executable(OlProduccionesBroadcaster WIN32 main.cpp motor.cpp config_wx.cpp emisor_directo.cpp)
set_target_properties(OlProduccionesBroadcaster PROPERTIES OUTPUT_NAME "OlProduccionesBroadcaster")
target_include_directories(OlProduccionesBroadcaster PRIVATE "${WX_LIB}/mswu" "${WX_DIR}/wxWidgets-3.2.6/include")
target_link_libraries(OlProduccionesBroadcaster PRIVATE olp winmm oleaut32 uiautomationcore wininet -municode
  "${WX_LIB}/libwxmsw32u.a" "${WX_LIB}/libwxpng.a" "${WX_LIB}/libwxjpeg.a" "${WX_LIB}/libwxtiff.a"
  "${WX_LIB}/libwxregexu.a" "${WX_LIB}/libwxexpat.a" "${WX_LIB}/libwxzlib.a"
  comdlg32 gdi32 comctl32 oleacc shell32 shlwapi version msimg32 uxtheme winspool advapi32)
# La marca de compilación usa __DATE__ y __TIME__ a propósito: es la fecha y hora del build.
if(WIN32)
  target_compile_options(OlProduccionesBroadcaster PRIVATE -Wno-date-time)
endif()
# zig ignora -mwindows: el subsistema se fija con el enlazador para que no abra ventana de consola.
if(WIN32)
  target_link_options(OlProduccionesBroadcaster PRIVATE "-Wl,--subsystem,windows")
  # Prueba: que el enlazador deje la información de depuración adentro del ejecutable.
  if(OLP_DWARF)
    target_link_options(OlProduccionesBroadcaster PRIVATE "-Wl,-debug:dwarf")
  endif()
endif()

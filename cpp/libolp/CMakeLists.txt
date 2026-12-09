add_library(olp STATIC src/json.cpp src/config.cpp src/audio_engine.cpp src/updater.cpp src/a11y.cpp src/http.cpp src/voz.cpp)
target_include_directories(olp PUBLIC include)
target_compile_definitions(olp PUBLIC UNICODE _UNICODE WIN32_LEAN_AND_MEAN)
target_link_libraries(olp PUBLIC user32 gdi32 comctl32 ole32 oleacc oleaut32 uuid winmm shell32 wininet uiautomationcore)

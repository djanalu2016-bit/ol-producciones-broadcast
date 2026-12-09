add_executable(OlProduccionesRadios WIN32 main.cpp)
target_link_libraries(OlProduccionesRadios PRIVATE olp mfplay mfplat mfuuid oleaut32 uiautomationcore wininet -municode)

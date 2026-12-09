add_executable(OlProduccionesTV WIN32 main.cpp)
target_link_libraries(OlProduccionesTV PRIVATE olp mfplay mfplat mfuuid oleaut32 uiautomationcore wininet -municode)

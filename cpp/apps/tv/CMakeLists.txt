add_executable(OlProduccionesTV WIN32 main.cpp)
set_target_properties(OlProduccionesTV PROPERTIES OUTPUT_NAME "OlProduccionesTV")
target_link_libraries(OlProduccionesTV PRIVATE olp mfplay mfplat mfuuid oleaut32 uiautomationcore wininet -municode)

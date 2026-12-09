add_executable(OlProduccionesRadios WIN32 main.cpp)
set_target_properties(OlProduccionesRadios PROPERTIES OUTPUT_NAME "OlProducciones")
target_link_libraries(OlProduccionesRadios PRIVATE olp mfplay mfplat mfuuid oleaut32 uiautomationcore wininet -municode)

#pragma once
// Accesibilidad común: nombre accesible explícito para controles (UI Automation y MSAA lo leen con NVDA).
#ifdef _WIN32
#include <windows.h>
namespace olp {
// Pone el nombre accesible de un control. Devuelve false si el sistema no lo permite (el control conserva su etiqueta normal).
bool setAccessibleName(HWND control, const wchar_t* nombre);
}
#else
namespace olp {
// En Linux el nombre accesible va por AT-SPI (pendiente de integrar). Devuelve false mientras tanto.
bool setAccessibleName(void* control, const char* nombre);
}
#endif

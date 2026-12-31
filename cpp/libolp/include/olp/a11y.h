#pragma once
// Accesibilidad común: nombre accesible explícito para controles (UI Automation y MSAA lo leen con NVDA).
#ifdef _WIN32
#include <windows.h>
namespace olp {
// Pone el nombre accesible de un control. Devuelve false si el sistema no lo permite (el control conserva su etiqueta normal).
bool setAccessibleName(HWND control, const wchar_t* nombre);
// Deja un control fuera del árbol accesible: sigue visible y funcionando con el mouse y con los
// atajos, pero el lector de pantalla no lo encuentra ni lo anuncia por ninguna vía.
bool ocultarAlLector(HWND control);
}
#else
namespace olp {
// En Linux el nombre accesible va por AT-SPI (pendiente de integrar). Devuelve false mientras tanto.
bool setAccessibleName(void* control, const char* nombre);
}
#endif

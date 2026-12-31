#pragma once
// Avisos hablados por el lector de pantalla activo (igual que la versión C#):
// NVDA por su puente nvdaControllerClient si está instalado; si no, notificación de UI Automation.
// Nunca sintetizador propio (sin SAPI ni voz de respaldo); sin lector no habla.
#include <string>
#ifdef _WIN32
#include <windows.h>
namespace olp {
// Anuncia un texto. ventana sirve de ancla para la notificación UIA (puede ser la ventana principal).
// Carga la biblioteca del lector una sola vez, temprano y desde un solo hilo.
void prepararVoz();

void hablar(HWND ventana, const std::wstring& texto);
}
#else
namespace olp {
// En Linux el aviso sale por speech-dispatcher (el canal de Orca). Sin lector, no dice nada.
// Carga la biblioteca del lector una sola vez, temprano y desde un solo hilo.
void prepararVoz();

void hablar(const std::wstring& texto);
}
#endif

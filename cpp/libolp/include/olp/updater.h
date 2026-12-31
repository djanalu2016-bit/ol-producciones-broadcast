#pragma once
// Actualizador común. Lee el mismo version-windows.json que la versión C# y compara versiones sin depender de la red (la descarga va aparte).
#include <string>
namespace olp {
struct Manifest { std::string version, url, sha256, notas; bool ok = false; };
Manifest parseManifest(const std::string& jsonText);
// Devuelve <0, 0 o >0 como strcmp, comparando "1.0.9" con "1.0.10" número a número.
int compareVersions(const std::string& a, const std::string& b);
inline bool hayActualizacion(const std::string& instalada, const Manifest& m) { return m.ok && compareVersions(m.version, instalada) > 0; }
}
namespace olp {
// Autoactualización silenciosa: en un hilo aparte lee el JSON de versiones (mismo formato que C#),
// y si hay una versión mayor descarga el instalador, verifica su SHA-256 y lo lanza con /actualizar;
// después pide cerrar la ventana para que el instalador reemplace los archivos. Sin ventanas ni avisos.
void autoActualizarSilencioso(void* hwndVentana, const std::wstring& jsonUrl, const std::string& instalada);
// Consulta el canal sin descargar nada, para el ítem "Buscar actualizaciones" del menú.
// Devuelve true si pudo leer el canal. Si hay una versión mayor, la deja en `version`; si no, la
// deja vacía. Si no pudo, el motivo queda en `error`.
bool consultarCanal(const std::wstring& jsonUrl, const std::string& instalada,
                    std::string& version, std::string& error);
}

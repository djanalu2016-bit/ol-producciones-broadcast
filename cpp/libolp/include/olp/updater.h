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

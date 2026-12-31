#pragma once
// Duración de un archivo de audio leyendo sólo la cabecera, y listado de una carpeta por extensión.
// No decodifica: sirve para mostrar duraciones y para el planificador.
#include <string>
#include <vector>

namespace olp {

// Devuelve verdadero y los segundos si la duración se puede resolver sólo con la cabecera.
bool duracionDeAudio(const std::string& ruta, double& segundos);

// Archivos (no carpetas) de la carpeta cuyos nombres terminan en alguna de las extensiones dadas,
// en minúsculas y con punto (".mp3"). Devuelve la lista vacía si no puede abrir la carpeta.
std::vector<std::string> archivosDeCarpeta(const std::string& carpeta,
                                           const std::vector<std::string>& extensiones);

}  // namespace olp

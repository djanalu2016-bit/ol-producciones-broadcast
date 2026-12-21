#pragma once
// Lectura de archivos de audio para el aire.
// Deja todo en el mismo formato que usa el motor: estéreo entrelazado a 44100 Hz.
// Formatos: WAV (PCM 16, 24 o 32 bits y float de 32), MP3 y OGG Vorbis.
#include <string>
#include <vector>

namespace olp {

const int kFrecuenciaAire = 44100;

// Carga el archivo y lo deja en 'datos' como estéreo entrelazado a 44100 Hz.
// Devuelve false y explica el motivo en 'error' si no se puede.
bool cargarAudio(const std::string& ruta, std::vector<float>& datos, std::string& error);

// Igual, y deja en 'formato' qué se leyó ("WAV", "MP3", "OGG") y los datos originales.
bool cargarAudio(const std::string& ruta, std::vector<float>& datos, std::string& error,
                 std::string* formato, int* hzOriginal, int* canalesOriginal);

}  // namespace olp

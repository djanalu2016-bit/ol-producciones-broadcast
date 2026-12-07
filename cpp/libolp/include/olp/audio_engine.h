#pragma once
// Motor de audio (en construcción). Diseño: mezclador de float estéreo a 44100 Hz con decks, micrófonos, líneas y jingles,
// ducking, y hasta 4 salidas (Master 1, Master 2, Monitor 1, Monitor 2) con volumen y silencio al abrir micrófono.
#include <vector>
namespace olp {
// Mezcla n fotogramas estéreo de varias fuentes en 'out', aplicando ganancia de cada una. Es la base del mezclador y se puede probar sin dispositivo.
struct Fuente { const float* datos; int fotogramas; float ganancia; };
void mezclar(const std::vector<Fuente>& fuentes, float* out, int fotogramas);
// Convierte un porcentaje 0-100 a ganancia lineal con curva cuadrática (mismo criterio que la versión C#).
float gananciaDePorcentaje(int pct);
// Ducking: devuelve la ganancia de la música cuando suena una voz, con duckPct = porcentaje al que baja.
float gananciaConDucking(bool vozActiva, int duckPct);
// Nivel pico en dBFS de un bloque; devuelve -120 si es silencio.
float picoDbfs(const float* datos, int muestras);
}

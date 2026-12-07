#include <olp/audio_engine.h>
#include <algorithm>
#include <cmath>
namespace olp {
void mezclar(const std::vector<Fuente>& fuentes, float* out, int fotogramas) {
  std::fill(out, out + (size_t)fotogramas * 2, 0.0f);
  for (const auto& f : fuentes) {
    int n = std::min(f.fotogramas, fotogramas);
    for (int i = 0; i < n * 2; i++) out[i] += f.datos[i] * f.ganancia;
  }
  for (int i = 0; i < fotogramas * 2; i++) out[i] = std::max(-1.0f, std::min(1.0f, out[i]));
}
float gananciaDePorcentaje(int pct) { pct = std::max(0, std::min(100, pct)); float x = pct / 100.0f; return x * x; }
float gananciaConDucking(bool vozActiva, int duckPct) { return vozActiva ? std::max(0, std::min(100, duckPct)) / 100.0f : 1.0f; }
float picoDbfs(const float* d, int n) { float p = 0; for (int i = 0; i < n; i++) p = std::max(p, std::fabs(d[i])); return p < 1e-6f ? -120.0f : 20.0f * std::log10(p); }
}

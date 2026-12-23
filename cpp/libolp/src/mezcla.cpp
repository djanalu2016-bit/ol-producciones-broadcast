#include <olp/mezcla.h>

#include <cmath>

namespace olp {

float deDb(float db) {
  if (db <= -120.0f) return 0.0f;
  return std::pow(10.0f, db / 20.0f);
}

float aDb(float ganancia) {
  if (ganancia <= 0.0f) return -120.0f;
  return 20.0f * std::log10(ganancia);
}

float puntoDeFundido(Curva curva, float t) {
  if (t <= 0.0f) return 0.0f;
  if (t >= 1.0f) return 1.0f;
  if (curva == Curva::Lineal) return t;
  // Cuarto de circunferencia: sale y entrada cumplen salida^2 + entrada^2 = 1.
  const float angulo = t * 1.5707963267948966f;
  return std::sin(angulo);
}

void aplicarFundido(float* muestras, size_t n, float desde, float hasta, Curva curva) {
  if (muestras == nullptr || n == 0) return;
  if (n == 1) {
    muestras[0] *= hasta;
    return;
  }
  for (size_t i = 0; i < n; i++) {
    const float t = static_cast<float>(i) / static_cast<float>(n - 1);
    float g = 0.0f;
    if (curva == Curva::Lineal) {
      g = desde + (hasta - desde) * t;
    } else {
      // Para igual potencia se interpolan las dos ramas de la curva, no la ganancia.
      const float entrada = puntoDeFundido(Curva::IgualPotencia, 1.0f - t);
      const float salida = puntoDeFundido(Curva::IgualPotencia, t);
      g = desde * salida + hasta * entrada;
    }
    muestras[i] *= g;
  }
}

void cruzar(float* a, const float* b, size_t n, Curva curva) {
  if (a == nullptr || n == 0) return;
  for (size_t i = 0; i < n; i++) {
    const float t = (n == 1) ? 1.0f : static_cast<float>(i) / static_cast<float>(n - 1);
    const float apagada = puntoDeFundido(curva, 1.0f - t);
    const float encendida = puntoDeFundido(curva, t);
    a[i] = a[i] * apagada + (b ? b[i] : 0.0f) * encendida;
  }
}

void sumar(float* destino, const float* fuente, size_t n, float ganancia) {
  if (destino == nullptr || fuente == nullptr) return;
  for (size_t i = 0; i < n; i++) destino[i] += fuente[i] * ganancia;
}

float picoDe(const float* muestras, size_t n) {
  float pico = 0.0f;
  if (muestras == nullptr) return pico;
  for (size_t i = 0; i < n; i++) {
    const float v = std::fabs(muestras[i]);
    if (v > pico) pico = v;
  }
  return pico;
}

size_t limitar(float* muestras, size_t n, float techo) {
  size_t tocadas = 0;
  if (muestras == nullptr || techo <= 0.0f) return tocadas;
  for (size_t i = 0; i < n; i++) {
    if (muestras[i] > techo) {
      muestras[i] = techo;
      tocadas++;
    } else if (muestras[i] < -techo) {
      muestras[i] = -techo;
      tocadas++;
    }
  }
  return tocadas;
}

void Atenuador::irA(float db) { objetivoDb = db; }

float Atenuador::avanzar(float segundos) {
  if (segundos < 0.0f) segundos = 0.0f;
  const float diferencia = objetivoDb - nivelDb;
  if (diferencia != 0.0f) {
    const float velocidad = diferencia < 0.0f ? bajadaDbPorSeg : subidaDbPorSeg;
    const float paso = velocidad * segundos;
    if (std::fabs(diferencia) <= paso) nivelDb = objetivoDb;
    else nivelDb += (diferencia < 0.0f ? -paso : paso);
  }
  return deDb(nivelDb);
}

}  // namespace olp

#include <olp/sonoridad.h>

#include <cmath>

namespace olp {
namespace {


const double PI = 3.14159265358979323846;

// Parámetros del prototipo analógico del filtro K. Con estos se calculan los coeficientes para
// cualquier frecuencia de muestreo; a 48 kHz tienen que dar los que publica la norma, y eso se
// comprueba en las pruebas.
const double F0_AGUDOS = 1681.974450955533, GANANCIA_AGUDOS_DB = 3.999843853973347;
const double Q_AGUDOS = 0.7071752369554196;
const double F0_GRAVES = 38.13547087602444, Q_GRAVES = 0.5003270373238773;

struct Coeficientes {
  double b0, b1, b2, a1, a2;
};

Coeficientes agudos(double tasa) {
  const double K = std::tan(PI * F0_AGUDOS / tasa);
  const double Vh = std::pow(10.0, GANANCIA_AGUDOS_DB / 20.0);
  const double Vb = std::pow(Vh, 0.4996667741545416);
  const double a0 = 1.0 + K / Q_AGUDOS + K * K;
  Coeficientes c;
  c.b0 = (Vh + Vb * K / Q_AGUDOS + K * K) / a0;
  c.b1 = 2.0 * (K * K - Vh) / a0;
  c.b2 = (Vh - Vb * K / Q_AGUDOS + K * K) / a0;
  c.a1 = 2.0 * (K * K - 1.0) / a0;
  c.a2 = (1.0 - K / Q_AGUDOS + K * K) / a0;
  return c;
}

Coeficientes graves(double tasa) {
  const double K = std::tan(PI * F0_GRAVES / tasa);
  const double a0 = 1.0 + K / Q_GRAVES + K * K;
  Coeficientes c;
  // La norma deja el numerador de esta etapa sin normalizar: b = 1, -2, 1 tal cual.
  c.b0 = 1.0;
  c.b1 = -2.0;
  c.b2 = 1.0;
  c.a1 = 2.0 * (K * K - 1.0) / a0;
  c.a2 = (1.0 - K / Q_GRAVES + K * K) / a0;
  return c;
}

const double DESFASE = -0.691;
const double COMPUERTA_ABSOLUTA = -70.0;
const double COMPUERTA_RELATIVA = -10.0;

double aLufs(double mediaCuadrados) {
  if (mediaCuadrados <= 0.0) return -120.0;
  return DESFASE + 10.0 * std::log10(mediaCuadrados);
}

// Interpolador para el pico real: cuatro fases, dieciséis coeficientes cada una.
// Cantidad impar a proposito: con una cantidad par el centro cae entre dos coeficientes y las
// fases de a medio paso se anulan entre si (el filtro se vuelve un simple retardo).
const int TAP = 33;
const int FASES = 4;
struct BancoDeFases {
  float c[FASES][TAP];
  BancoDeFases() {
    for (int f = 0; f < FASES; f++) {
      const double desfase = (double)f / FASES;
      double suma = 0.0;
      for (int k = 0; k < TAP; k++) {
        // La suma corre hacia atras en el tiempo (x[i-k]), asi que el desfase va restando.
        const double t = (double)k - (TAP - 1) / 2.0 - desfase;
        const double sinc = (std::fabs(t) < 1e-9) ? 1.0 : std::sin(PI * t) / (PI * t);
        const double ang = 2.0 * PI * (k + 0.5) / TAP;
        const double ventana = 0.42 - 0.5 * std::cos(ang) + 0.08 * std::cos(2.0 * ang);
        c[f][k] = (float)(sinc * ventana);
        suma += c[f][k];
      }
      for (int k = 0; k < TAP; k++) c[f][k] = (float)(c[f][k] / suma);
    }
  }
};
const BancoDeFases& banco() {
  static BancoDeFases b;
  return b;
}

}  // namespace

double MedidorSonoridad::log10_(double v) { return std::log10(v); }

MedidorSonoridad::MedidorSonoridad(int tasa) {
  if (tasa < 8000) tasa = 48000;
  tasa_ = tasa;
  bloque_ = (int)(0.400 * tasa);
  paso_ = (int)(0.100 * tasa);
  const Coeficientes a = agudos((double)tasa), g = graves((double)tasa);
  k1_[0][0] = a.b0; k1_[0][1] = a.b1; k1_[0][2] = a.b2;
  k2_[0][0] = a.a1; k2_[0][1] = a.a2;
  k1_[1][0] = g.b0; k1_[1][1] = g.b1; k1_[1][2] = g.b2;
  k2_[1][0] = g.a1; k2_[1][1] = g.a2;
  reiniciar();
}

// Coeficientes calculados, para comprobar contra los que publica la norma.
void coeficientesDelFiltroK(int tasa, double agudosB[3], double agudosA[2], double gravesB[3],
                            double gravesA[2]) {
  const Coeficientes a = agudos((double)tasa), g = graves((double)tasa);
  agudosB[0] = a.b0; agudosB[1] = a.b1; agudosB[2] = a.b2; agudosA[0] = a.a1; agudosA[1] = a.a2;
  gravesB[0] = g.b0; gravesB[1] = g.b1; gravesB[2] = g.b2; gravesA[0] = g.a1; gravesA[1] = g.a2;
}

void MedidorSonoridad::reiniciar() {
  for (int c = 0; c < 2; c++) {
    etapa1_[c] = Biquad{k1_[0][0], k1_[0][1], k1_[0][2], k2_[0][0], k2_[0][1], 0, 0, 0, 0};
    etapa2_[c] = Biquad{k1_[1][0], k1_[1][1], k1_[1][2], k2_[1][0], k2_[1][1], 0, 0, 0, 0};
  }
  ventana_.assign((size_t)bloque_, 0.0);
  ventanaUsada_ = 0;
  ventanaPos_ = 0;
  sumaVentana_ = 0.0;
  totalMuestras_ = 0;
  desdeBloque_ = 0;
  bloques_.clear();
  picoReal_ = 0.0f;
}

void MedidorSonoridad::medirPicoReal(const float* x, size_t marcos, int canales) {
  const BancoDeFases& b = banco();
  for (size_t i = 0; i < marcos; i++) {
    for (int c = 0; c < canales; c++) {
      const float a = std::fabs(x[i * canales + c]);
      if (a > picoReal_) picoReal_ = a;
      if (i >= (size_t)TAP - 1) {
        for (int f = 1; f < FASES; f++) {
          float suma = 0.0f;
          for (int k = 0; k < TAP; k++) suma += b.c[f][k] * x[(i - (size_t)k) * canales + c];
          const float av = std::fabs(suma);
          if (av > picoReal_) picoReal_ = av;
        }
      }
    }
  }
}

void MedidorSonoridad::agregar(const float* entrelazadas, size_t marcos, int canales) {
  if (entrelazadas == nullptr || marcos == 0 || canales <= 0) return;
  if (canales > 2) canales = 2;
  medirPicoReal(entrelazadas, marcos, canales);
  for (size_t i = 0; i < marcos; i++) {
    double suma = 0.0;
    for (int c = 0; c < canales; c++) {
      const double y = etapa2_[c].paso(etapa1_[c].paso((double)entrelazadas[i * canales + c]));
      suma += y * y;
    }
    sumaVentana_ -= ventana_[ventanaPos_];
    ventana_[ventanaPos_] = suma;
    sumaVentana_ += suma;
    ventanaPos_ = (ventanaPos_ + 1) % (size_t)bloque_;
    if (ventanaUsada_ < (size_t)bloque_) ventanaUsada_++;
    totalMuestras_++;
    desdeBloque_++;
    if (ventanaUsada_ == (size_t)bloque_ && desdeBloque_ >= paso_) {
      desdeBloque_ = 0;
      bloques_.push_back(sumaVentana_ / (double)bloque_);
    }
  }
}

float MedidorSonoridad::integradaLufs() const {
  if (bloques_.empty()) return -120.0f;
  double suma = 0.0;
  int cuentan = 0;
  for (double z : bloques_) {
    if (aLufs(z) < COMPUERTA_ABSOLUTA) continue;
    suma += z;
    cuentan++;
  }
  if (cuentan == 0) return -120.0f;
  const double umbralRelativo = aLufs(suma / cuentan) + COMPUERTA_RELATIVA;
  suma = 0.0;
  cuentan = 0;
  for (double z : bloques_) {
    const double l = aLufs(z);
    if (l < COMPUERTA_ABSOLUTA || l < umbralRelativo) continue;
    suma += z;
    cuentan++;
  }
  if (cuentan == 0) return -120.0f;
  return (float)aLufs(suma / cuentan);
}

LecturaSonoridad MedidorSonoridad::leer() const {
  LecturaSonoridad l;
  l.integradaLufs = integradaLufs();
  l.picoRealDbtp = picoRealDbtp();
  l.bloques = (int)bloques_.size();
  if (!bloques_.empty()) l.momentaneaLufs = (float)aLufs(bloques_.back());
  if (bloques_.size() >= 30) {
    double suma = 0.0;
    for (size_t i = bloques_.size() - 30; i < bloques_.size(); i++) suma += bloques_[i];
    l.cortaLufs = (float)aLufs(suma / 30.0);
  }
  return l;
}

}  // namespace olp

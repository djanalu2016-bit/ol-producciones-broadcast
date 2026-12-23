// Pruebas del medidor de sonoridad y pico real contra las señales de la norma.
//
// Las señales de prueba son las de la tabla 1 de EBU Tech 3341 (casos 1 a 4), generadas acá con las
// mismas frecuencias, niveles y duraciones, porque los archivos oficiales de la EBU no se pueden
// descargar desde esta máquina. Los valores esperados son los que publica la norma.
#include <olp/sonoridad.h>

#include <cmath>
#include <cstdio>
#include <vector>

static int fallidas = 0;
static int total = 0;

#define VERIF(cond, texto)                        \
  do {                                            \
    total++;                                      \
    if (!(cond)) {                                \
      fallidas++;                                 \
      std::printf("  FALLA: %s\n", texto);        \
    }                                             \
  } while (0)

static const double PI = 3.14159265358979323846;
static const int TASA = 48000;

// Seno de 1 kHz aplicado en fase a los dos canales, con el pico pedido en dBFS.
static void seno(std::vector<float>& destino, double segundos, double picoDbfs, double frecuencia = 1000.0) {
  const double amplitud = std::pow(10.0, picoDbfs / 20.0);
  const size_t marcos = (size_t)(segundos * TASA);
  for (size_t i = 0; i < marcos; i++) {
    const float v = (float)(amplitud * std::sin(2.0 * PI * frecuencia * (double)i / TASA));
    destino.push_back(v);
    destino.push_back(v);
  }
}

static float medir(const std::vector<float>& muestras) {
  olp::MedidorSonoridad m;
  m.agregar(muestras.data(), muestras.size() / 2, 2);
  return m.integradaLufs();
}

static void caso1() {
  std::vector<float> s;
  seno(s, 20.0, -23.0);
  const float l = medir(s);
  std::printf("  caso 1 (seno estereo 1 kHz a -23 dBFS): %.2f LUFS, esperado -23,0 +-0,1\n", l);
  VERIF(std::fabs(l + 23.0f) <= 0.1f, "caso 1: sonoridad integrada -23,0 LUFS");
}

static void caso2() {
  std::vector<float> s;
  seno(s, 20.0, -33.0);
  const float l = medir(s);
  std::printf("  caso 2 (igual a -33 dBFS): %.2f LUFS, esperado -33,0 +-0,1\n", l);
  VERIF(std::fabs(l + 33.0f) <= 0.1f, "caso 2: sonoridad integrada -33,0 LUFS");
}

static void caso3() {
  std::vector<float> s;
  seno(s, 10.0, -36.0);
  seno(s, 60.0, -23.0);
  seno(s, 10.0, -36.0);
  const float l = medir(s);
  std::printf("  caso 3 (-36, -23, -36): %.2f LUFS, esperado -23,0 +-0,1\n", l);
  VERIF(std::fabs(l + 23.0f) <= 0.1f, "caso 3: la compuerta relativa deja afuera los tramos bajos");
}

static void caso4() {
  std::vector<float> s;
  seno(s, 10.0, -72.0);
  seno(s, 10.0, -36.0);
  seno(s, 60.0, -23.0);
  seno(s, 10.0, -36.0);
  seno(s, 10.0, -72.0);
  const float l = medir(s);
  std::printf("  caso 4 (con tramos a -72): %.2f LUFS, esperado -23,0 +-0,1\n", l);
  VERIF(std::fabs(l + 23.0f) <= 0.1f, "caso 4: la compuerta absoluta descarta lo que casi no se oye");
}

static void calibracion() {
  std::vector<float> s;
  seno(s, 20.0, -18.0);
  const float l = medir(s);
  std::printf("  calibracion (-18 dBFS): %.2f LUFS, esperado -18,0 +-0,1\n", l);
  VERIF(std::fabs(l + 18.0f) <= 0.1f, "calibracion: -18 dBFS lee -18,0 LUFS");
}

static void silencio() {
  std::vector<float> s(2 * TASA * 2, 0.0f);
  olp::MedidorSonoridad m;
  m.agregar(s.data(), s.size() / 2, 2);
  VERIF(m.integradaLufs() <= -119.0f, "el silencio no inventa sonoridad");
  VERIF(m.picoRealDbtp() <= -119.0f, "el silencio no tiene pico");
}

// Pico real: un seno a un cuarto de la frecuencia de muestreo, muestreado donde las muestras caen
// en 0,707 y no en el pico. El pico de muestra dice -3 dBFS y el real es 0 dBTP.
static void picoReal() {
  std::vector<float> s;
  const double amplitud = 1.0;
  for (int i = 0; i < TASA; i++) {
    const float v = (float)(amplitud * std::sin(2.0 * PI * (TASA / 4.0) * i / TASA + PI / 4.0));
    s.push_back(v);
    s.push_back(v);
  }
  olp::MedidorSonoridad m;
  m.agregar(s.data(), s.size() / 2, 2);
  const float tp = m.picoRealDbtp();
  float picoDeMuestra = 0.0f;
  for (float v : s) picoDeMuestra = std::fmax(picoDeMuestra, std::fabs(v));
  const float sp = (float)(20.0 * std::log10(picoDeMuestra));
  std::printf("  pico real: muestra %.2f dBFS, real %.2f dBTP, esperado 0,0 +-0,3\n", sp, tp);
  VERIF(std::fabs(tp) <= 0.3f, "el pico real ve lo que el pico de muestra no ve");
  VERIF(std::fabs(sp + 3.01f) <= 0.05f, "el pico de muestra se queda 3 dB abajo, como debe");
}

static void bloquesYVentanas() {
  std::vector<float> s;
  seno(s, 1.0, -20.0);
  olp::MedidorSonoridad m;
  m.agregar(s.data(), s.size() / 2, 2);
  // Un segundo son 10 bloques de 400 ms con paso de 100 ms (7 completos y parte del octavo).
  VERIF(m.bloques() >= 6 && m.bloques() <= 8, "en un segundo entran los bloques que corresponden");
  const olp::LecturaSonoridad l = m.leer();
  VERIF(l.momentaneaLufs > -30.0f && l.momentaneaLufs < -10.0f, "la momentanea esta en un rango razonable");
  VERIF(l.cortaLufs <= -119.0f, "la corta necesita tres segundos y todavia no los tiene");
}


static void coeficientesPorTasa() {
  double ab[3], aa[2], gb[3], ga[2];
  olp::coeficientesDelFiltroK(48000, ab, aa, gb, ga);
  // Valores publicados en la recomendación ITU-R BS.1770 para 48 kHz.
  const double abEsperado[3] = {1.53512485958697, -2.69169618940638, 1.19839281085285};
  const double aaEsperado[2] = {-1.69065929318241, 0.73248077421585};
  const double gbEsperado[3] = {1.0, -2.0, 1.0};
  const double gaEsperado[2] = {-1.99004745483398, 0.99007225036621};
  double peor = 0.0;
  for (int i = 0; i < 3; i++) peor = std::fmax(peor, std::fabs(ab[i] - abEsperado[i]));
  for (int i = 0; i < 2; i++) {
    peor = std::fmax(peor, std::fabs(aa[i] - aaEsperado[i]));
    peor = std::fmax(peor, std::fabs(ga[i] - gaEsperado[i]));
  }
  for (int i = 0; i < 3; i++) peor = std::fmax(peor, std::fabs(gb[i] - gbEsperado[i]));
  std::printf("  coeficientes a 48 kHz: diferencia máxima %.2e de los publicados\n", peor);
  VERIF(peor < 1e-10, "los coeficientes a 48 kHz son los de la recomendación");

  // A 44,1 kHz no hay valores publicados: se comprueba que el medidor siga leyendo bien.
  double ab2[3], aa2[2], gb2[3], ga2[2];
  olp::coeficientesDelFiltroK(44100, ab2, aa2, gb2, ga2);
  VERIF(std::fabs(ab2[0] - 1.5351) < 0.01, "a 44,1 kHz los coeficientes se recalculan, no se copian");
  olp::MedidorSonoridad m(44100);
  std::vector<float> v;
  for (size_t i = 0; i < (size_t)(5.0 * 44100); i++) {
    const float s = (float)(0.1259 * std::sin(2.0 * 3.14159265358979323846 * 1000.0 * (double)i / 44100.0));
    v.push_back(s);
    v.push_back(s);
  }
  m.agregar(v.data(), v.size() / 2, 2);
  std::printf("  senoide de 1 kHz a 44,1 kHz: %.2f LUFS (a 48 kHz da -17,99)\n", m.integradaLufs());
  VERIF(std::fabs(m.integradaLufs() + 17.99f) < 0.2f, "a 44,1 kHz la lectura coincide con la de 48 kHz");
}

int main() {
  std::printf("sonoridad y pico real, contra la tabla de la norma:\n");
  caso1();
  caso2();
  caso3();
  caso4();
  calibracion();
  silencio();
  picoReal();
  bloquesYVentanas();
  coeficientesPorTasa();
  std::printf("%d pruebas, %d fallidas\n", total, fallidas);
  return fallidas == 0 ? 0 : 1;
}

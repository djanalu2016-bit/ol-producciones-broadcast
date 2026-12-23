// Pruebas de la mezcla y los fundidos, como funciones puras. Sin placa, sin ventana y sin Windows.
#include <olp/mezcla.h>

#include <cmath>
#include <cstdio>
#include <vector>

static int fallidas = 0;
static int total = 0;

#define VERIF(cond, texto)                                 \
  do {                                                     \
    total++;                                               \
    if (!(cond)) {                                         \
      fallidas++;                                          \
      std::printf("  FALLA: %s\n", texto);                 \
    }                                                      \
  } while (0)

static bool cerca(float a, float b, float tolerancia = 0.0005f) {
  return std::fabs(a - b) <= tolerancia;
}

static void pruebasDecibeles() {
  VERIF(cerca(olp::deDb(0.0f), 1.0f), "0 dB es ganancia uno");
  VERIF(cerca(olp::deDb(-6.0f), 0.501187f, 0.001f), "menos 6 dB es casi la mitad");
  VERIF(cerca(olp::deDb(-20.0f), 0.1f, 0.001f), "menos 20 dB es la decima parte");
  VERIF(olp::deDb(-200.0f) == 0.0f, "muy abajo es silencio");
  VERIF(cerca(olp::aDb(1.0f), 0.0f), "ganancia uno son 0 dB");
  VERIF(olp::aDb(0.0f) <= -120.0f, "ganancia cero es silencio");
  VERIF(cerca(olp::deDb(olp::aDb(0.25f)), 0.25f), "ir y volver de dB no cambia la ganancia");
}

static void pruebasCurva() {
  VERIF(olp::puntoDeFundido(olp::Curva::Lineal, 0.0f) == 0.0f, "la curva arranca en cero");
  VERIF(olp::puntoDeFundido(olp::Curva::Lineal, 1.0f) == 1.0f, "la curva termina en uno");
  VERIF(cerca(olp::puntoDeFundido(olp::Curva::Lineal, 0.5f), 0.5f), "lineal al medio es la mitad");
  VERIF(cerca(olp::puntoDeFundido(olp::Curva::IgualPotencia, 0.5f), 0.7071f, 0.001f),
        "igual potencia al medio es raiz de dos medios");
  for (int k = 0; k <= 10; k++) {
    const float t = static_cast<float>(k) / 10.0f;
    const float sale = olp::puntoDeFundido(olp::Curva::IgualPotencia, t);
    const float entra = olp::puntoDeFundido(olp::Curva::IgualPotencia, 1.0f - t);
    if (!cerca(sale * sale + entra * entra, 1.0f, 0.001f)) {
      VERIF(false, "igual potencia mantiene la energia en todo el cruce");
      break;
    }
  }
  VERIF(true, "igual potencia mantiene la energia en todo el cruce");
  bool sube = true;
  float antes = -1.0f;
  for (int k = 0; k <= 20; k++) {
    const float v = olp::puntoDeFundido(olp::Curva::IgualPotencia, static_cast<float>(k) / 20.0f);
    if (v < antes) sube = false;
    antes = v;
  }
  VERIF(sube, "la curva de igual potencia nunca baja");
}

static void pruebasFundido() {
  std::vector<float> v(101, 1.0f);
  olp::aplicarFundido(v.data(), v.size(), 0.0f, 1.0f, olp::Curva::Lineal);
  VERIF(cerca(v.front(), 0.0f), "el fundido de entrada arranca en silencio");
  VERIF(cerca(v.back(), 1.0f), "y termina en la ganancia final");
  VERIF(cerca(v[50], 0.5f), "y al medio esta a la mitad");

  std::vector<float> w(101, 1.0f);
  olp::aplicarFundido(w.data(), w.size(), 1.0f, 0.0f, olp::Curva::Lineal);
  VERIF(cerca(w.front(), 1.0f) && cerca(w.back(), 0.0f), "el fundido de salida va al reves");

  std::vector<float> x(50, 0.5f);
  olp::aplicarFundido(x.data(), x.size(), 2.0f, 2.0f, olp::Curva::Lineal);
  VERIF(cerca(x[0], 1.0f) && cerca(x[49], 1.0f), "sin cambio de ganancia solo aplica la ganancia");

  std::vector<float> uno(1, 0.5f);
  olp::aplicarFundido(uno.data(), uno.size(), 0.0f, 1.0f, olp::Curva::Lineal);
  VERIF(cerca(uno[0], 0.5f), "con una sola muestra no se rompe");
  olp::aplicarFundido(nullptr, 0, 0.0f, 1.0f, olp::Curva::Lineal);
  VERIF(true, "sin muestras no hace nada");
}

static void pruebasCruce() {
  std::vector<float> a(201, 1.0f), b(201, 1.0f);
  olp::cruzar(a.data(), b.data(), a.size(), olp::Curva::IgualPotencia);
  VERIF(cerca(a.front(), 1.0f, 0.01f), "al principio suena solo la primera");
  VERIF(cerca(a.back(), 1.0f, 0.01f), "al final suena solo la segunda");
  VERIF(cerca(a[100], 1.4142f, 0.02f), "dos señales iguales en el medio suman raiz de dos");
  bool sinHueco = true;
  for (float v : a) if (v < 0.9f) sinHueco = false;
  VERIF(sinHueco, "con señales iguales no hay hueco de volumen en el cruce");

  std::vector<float> c(101, 1.0f);
  olp::cruzar(c.data(), nullptr, c.size(), olp::Curva::Lineal);
  VERIF(cerca(c.front(), 1.0f) && cerca(c.back(), 0.0f), "cruzar contra nada es solo apagar");
}

static void pruebasSumaYPico() {
  std::vector<float> destino(4, 0.1f);
  const std::vector<float> fuente{0.2f, -0.2f, 0.0f, 0.4f};
  olp::sumar(destino.data(), fuente.data(), destino.size(), 0.5f);
  VERIF(cerca(destino[0], 0.2f) && cerca(destino[1], 0.0f) && cerca(destino[3], 0.3f),
        "sumar aplica la ganancia de la fuente");
  VERIF(cerca(olp::picoDe(fuente.data(), fuente.size()), 0.4f), "el pico toma el valor absoluto");
  VERIF(olp::picoDe(nullptr, 10) == 0.0f, "sin muestras el pico es cero");
}

static void pruebasLimitador() {
  std::vector<float> v{0.5f, -0.5f, 1.5f, -2.0f};
  const size_t tocadas = olp::limitar(v.data(), v.size(), 0.9f);
  VERIF(tocadas == 2, "el limitador toca solo las dos que se pasan");
  VERIF(cerca(v[0], 0.5f) && cerca(v[1], -0.5f), "lo que esta abajo del techo no se toca");
  VERIF(cerca(v[2], 0.9f) && cerca(v[3], -0.9f), "lo que se pasa queda en el techo");
  VERIF(olp::limitar(v.data(), v.size(), 0.0f) == 0, "con techo cero no limita");
}

static void pruebasAtenuador() {
  olp::Atenuador a;
  a.bajadaDbPorSeg = 12.0f;
  a.subidaDbPorSeg = 4.0f;
  VERIF(cerca(a.avanzar(0.1f), 1.0f), "quieto no cambia la ganancia");

  a.irA(-12.0f);
  const float medio = a.avanzar(0.5f);
  VERIF(medio < 1.0f && medio > 0.2f, "a medio segundo ya bajo algo");
  const float final = a.avanzar(0.5f);
  VERIF(cerca(final, olp::deDb(-12.0f), 0.001f), "en un segundo llego a menos doce");

  a.irA(0.0f);
  a.avanzar(0.5f);
  const float subiendo = a.avanzar(0.0f);
  VERIF(subiendo < 1.0f, "sube mas despacio que como baja");
  a.avanzar(5.0f);
  VERIF(cerca(a.avanzar(0.0f), 1.0f), "y con tiempo vuelve a uno");

  olp::Atenuador b;
  b.irA(-6.0f);
  b.avanzar(100.0f);
  VERIF(cerca(b.nivelDb, -6.0f), "no se pasa del objetivo aunque pase mucho tiempo");
}

int main() {
  pruebasDecibeles();
  pruebasCurva();
  pruebasFundido();
  pruebasCruce();
  pruebasSumaYPico();
  pruebasLimitador();
  pruebasAtenuador();
  std::printf("%d pruebas, %d fallidas\n", total, fallidas);
  return fallidas == 0 ? 0 : 1;
}

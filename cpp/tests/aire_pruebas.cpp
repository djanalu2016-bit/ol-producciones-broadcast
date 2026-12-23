// Pruebas de la cadena de aire: mezcla, atenuación por voz, ajuste de sonoridad y un solo
// limitador con techo de pico real. Todo sobre muestras generadas acá, sin placa.
#include <olp/aire.h>

#include <cmath>
#include <cstdio>
#include <vector>

static int fallidas = 0;
static int total = 0;

#define VERIF(cond, texto)                 \
  do {                                     \
    total++;                               \
    if (!(cond)) {                         \
      fallidas++;                          \
      std::printf("  FALLA: %s\n", texto); \
    }                                      \
  } while (0)

static const double PI = 3.14159265358979323846;
static const int TASA = 48000;

static std::vector<float> tono(double segundos, double picoDbfs, double hz = 1000.0) {
  std::vector<float> v;
  const double a = std::pow(10.0, picoDbfs / 20.0);
  for (size_t i = 0; i < (size_t)(segundos * TASA); i++) {
    const float s = (float)(a * std::sin(2.0 * PI * hz * (double)i / TASA));
    v.push_back(s);
    v.push_back(s);
  }
  return v;
}

// Procesa en bloques de 20 ms, como haría el motor.
static olp::EstadoDeAire correr(olp::CadenaDeAire& cadena, const std::vector<float>& fuente,
                                std::vector<float>& salida) {
  const size_t bloque = 960 * 2;  // 20 ms estéreo
  salida.assign(fuente.size(), 0.0f);
  for (size_t i = 0; i + bloque <= fuente.size(); i += bloque) {
    olp::FuenteDeAire f;
    f.muestras = fuente.data() + i;
    f.gananciaDb = 0.0f;
    cadena.procesar({f}, salida.data() + i, bloque / 2, 2);
  }
  return cadena.estado();
}

static void sumaConGanancias() {
  olp::CadenaDeAire c(TASA);
  olp::AjustesDeAire a;
  a.ajusteDeSonoridad = false;
  a.techoDbtp = 0.0f;   // sin limitar, para ver la suma limpia
  c.ajustes(a);
  const std::vector<float> uno = tono(0.1, -20.0);
  const std::vector<float> dos = tono(0.1, -20.0);
  std::vector<float> salida(uno.size(), 0.0f);
  olp::FuenteDeAire f1, f2;
  f1.muestras = uno.data(); f1.gananciaDb = 0.0f; f1.esMusica = false;
  f2.muestras = dos.data(); f2.gananciaDb = -6.0f; f2.esMusica = false;
  c.procesar({f1, f2}, salida.data(), uno.size() / 2, 2);
  float pico = 0.0f;
  for (float v : salida) pico = std::fmax(pico, std::fabs(v));
  // -20 dBFS más otro a -26 dBFS suman aproximadamente -18,6 dBFS.
  const double esperado = 20.0 * std::log10(std::pow(10.0, -20.0 / 20.0) + std::pow(10.0, -26.0 / 20.0));
  const double leido = 20.0 * std::log10(pico);
  std::printf("  suma de dos fuentes: %.2f dBFS, esperado %.2f\n", leido, esperado);
  VERIF(std::fabs(leido - esperado) < 0.2, "la suma con ganancias da lo que tiene que dar");

  olp::CadenaDeAire s(TASA);
  s.ajustes(a);
  olp::FuenteDeAire m1 = f1;
  m1.silenciada = true;
  std::vector<float> salida2(uno.size(), 0.0f);
  s.procesar({m1, f2}, salida2.data(), uno.size() / 2, 2);
  float pico2 = 0.0f;
  for (float v : salida2) pico2 = std::fmax(pico2, std::fabs(v));
  VERIF(std::fabs(20.0 * std::log10(pico2) + 26.0) < 0.2, "una fuente silenciada no suma");
}

static void atenuacionPorVoz() {
  olp::CadenaDeAire c(TASA);
  olp::AjustesDeAire a;
  a.ajusteDeSonoridad = false;
  a.techoDbtp = 0.0f;
  a.atenuacionMusicaDb = -12.0f;
  c.ajustes(a);
  const std::vector<float> musica = tono(0.2, -20.0);
  std::vector<float> salida(musica.size(), 0.0f);
  olp::FuenteDeAire f;
  f.muestras = musica.data();
  f.esMusica = true;

  c.atenuacionDeMusica(0.0f);
  c.procesar({f}, salida.data(), musica.size() / 2, 2);
  float sinAtenuar = 0.0f;
  for (float v : salida) sinAtenuar = std::fmax(sinAtenuar, std::fabs(v));

  olp::CadenaDeAire c2(TASA);
  c2.ajustes(a);
  c2.atenuacionDeMusica(1.0f);
  c2.procesar({f}, salida.data(), musica.size() / 2, 2);
  float atenuada = 0.0f;
  for (float v : salida) atenuada = std::fmax(atenuada, std::fabs(v));

  const double diferencia = 20.0 * std::log10(sinAtenuar / atenuada);
  std::printf("  atenuación por voz: %.2f dB de diferencia, configurado 12\n", diferencia);
  VERIF(std::fabs(diferencia - 12.0) < 0.2, "la música baja lo que dice la configuración");

  // La voz no se atenúa.
  olp::CadenaDeAire c3(TASA);
  c3.ajustes(a);
  c3.atenuacionDeMusica(1.0f);
  olp::FuenteDeAire voz;
  voz.muestras = musica.data();
  voz.esMusica = false;
  c3.procesar({voz}, salida.data(), musica.size() / 2, 2);
  float vozPico = 0.0f;
  for (float v : salida) vozPico = std::fmax(vozPico, std::fabs(v));
  VERIF(std::fabs(20.0 * std::log10(vozPico / sinAtenuar)) < 0.2, "la voz no se atenúa cuando habla");
}

static void limitadorYtecho() {
  olp::CadenaDeAire c(TASA);
  olp::AjustesDeAire a;
  a.ajusteDeSonoridad = false;
  a.techoDbtp = -1.5f;
  c.ajustes(a);
  // Señal caliente: picos de 0 dBFS con picos entre muestras.
  const std::vector<float> fuerte = tono(2.0, 0.0, TASA / 4.0);
  std::vector<float> salida;
  const olp::EstadoDeAire e = correr(c, fuerte, salida);
  std::printf("  limitador: pico real de salida %.2f dBTP, reducción %.1f dB\n",
              e.sonoridad.picoRealDbtp, e.reduccionLimitadorDb);
  VERIF(e.sonoridad.picoRealDbtp <= -1.4f, "la salida queda por debajo del techo de -1,5 dBTP");
  VERIF(e.reduccionLimitadorDb > 1.0f, "el limitador está trabajando con una señal caliente");

  // Con señal suave no tiene que tocar nada.
  olp::CadenaDeAire s(TASA);
  s.ajustes(a);
  const std::vector<float> suave = tono(1.0, -20.0);
  std::vector<float> salida2;
  const olp::EstadoDeAire e2 = correr(s, suave, salida2);
  VERIF(e2.reduccionLimitadorDb < 0.1f, "con señal suave el limitador no toca nada");
}

static void ajusteDeSonoridad() {
  olp::CadenaDeAire c(TASA);
  olp::AjustesDeAire a;
  a.objetivoLufs = -14.0f;
  a.ajusteDeSonoridad = true;
  a.velocidadAjusteDbPorSeg = 1.0f;   // el doble de la de fábrica, para no estirar la prueba
  a.rangoSubidaDb = 12.0f;
  a.rangoBajadaDb = 30.0f;
  a.techoDbtp = -1.5f;
  c.ajustes(a);
  // Programa a -26 LUFS aproximadamente: el ajuste tiene que subirlo hacia -14.
  const std::vector<float> programa = tono(90.0, -22.0);
  std::vector<float> salida;
  const olp::EstadoDeAire e = correr(c, programa, salida);
  std::printf("  ajuste de sonoridad: entrada cerca de -22 LUFS, salida %.2f LUFS, ganancia %.1f dB, pico %.2f dBTP\n",
              e.sonoridad.integradaLufs, e.gananciaAjusteDb, e.sonoridad.picoRealDbtp);
  VERIF(e.sonoridad.integradaLufs > -16.0f && e.sonoridad.integradaLufs < -13.0f,
        "el ajuste lleva el programa cerca de -14 LUFS");
  VERIF(std::fabs(e.gananciaAjusteDb - 8.0f) < 0.6f, "la ganancia de ajuste se queda en lo que faltaba");
  // El rango de subida, acotado: nunca pasa de rangoSubidaDb aunque falte más.
  olp::CadenaDeAire t(TASA);
  olp::AjustesDeAire b;
  b.objetivoLufs = -14.0f;
  b.ajusteDeSonoridad = true;
  b.velocidadAjusteDbPorSeg = 20.0f;
  b.rangoSubidaDb = 6.0f;
  b.rangoBajadaDb = 30.0f;
  b.techoDbtp = -1.5f;
  t.ajustes(b);
  const std::vector<float> flojo = tono(10.0, -40.0);
  std::vector<float> salida3;
  const olp::EstadoDeAire e3 = correr(t, flojo, salida3);
  std::printf("  con rango 6 dB y una señal que necesita 26: la ganancia llegó a %.2f dB\n", e3.gananciaAjusteDb);
  VERIF(e3.gananciaAjusteDb <= 6.01f && e3.gananciaAjusteDb > 5.9f, "el ajuste respeta el rango máximo");
  VERIF(e.sonoridad.picoRealDbtp <= -1.4f, "y el techo se sigue respetando con el ajuste puesto");
}

static void bajadaAmpliaYGananciaFijada() {
  olp::CadenaDeAire c(TASA);
  olp::AjustesDeAire a;
  a.objetivoLufs = -14.0f;
  a.techoDbtp = -1.5f;
  a.ajusteDeSonoridad = true;
  a.velocidadAjusteDbPorSeg = 0.5f;
  c.ajustes(a);
  const std::vector<float> caliente = tono(60.0, -1.0);
  std::vector<float> salida;
  const olp::EstadoDeAire e = correr(c, caliente, salida);
  std::printf("  programa caliente de 60 s: ganancia %.2f dB, salida %.2f LUFS, pico %.2f dBTP\n",
              e.gananciaAjusteDb, e.sonoridad.integradaLufs, e.sonoridad.picoRealDbtp);
  VERIF(e.gananciaAjusteDb < -12.0f, "la bajada ya no se frena en 12 dB");

  olp::CadenaDeAire f(TASA);
  f.ajustes(a);
  const float g = f.fijarGananciaDePrograma(-1.04f);
  std::printf("  ganancia fijada para un programa de -1,04 LUFS: %.2f dB\n", g);
  VERIF(std::fabs(g + 12.96f) < 0.05f, "la ganancia fijada es la que falta, sin esperar");
  std::vector<float> salida2;
  const olp::EstadoDeAire e2 = correr(f, caliente, salida2);
  std::printf("  con la ganancia fijada: salida %.2f LUFS, pico %.2f dBTP\n",
              e2.sonoridad.integradaLufs, e2.sonoridad.picoRealDbtp);
  VERIF(std::fabs(e2.sonoridad.integradaLufs + 14.0f) < 0.6f, "el programa entero queda en -14");
  VERIF(e2.sonoridad.picoRealDbtp <= -1.4f, "y el techo se respeta igual");

  olp::CadenaDeAire h(TASA);
  olp::AjustesDeAire b;
  b.objetivoLufs = -14.0f;
  b.rangoBajadaDb = 30.0f;
  h.ajustes(b);
  VERIF(std::fabs(h.gananciaPara(20.0f) + 30.0f) < 0.01f, "la bajada tiene tope en rangoBajadaDb");
  VERIF(std::fabs(h.gananciaPara(-90.0f) - 12.0f) < 0.01f, "la subida tiene tope en rangoSubidaDb");
}

static void mismaEntradaYSalida() {
  olp::AjustesDeAire a;
  a.ajusteDeSonoridad = false;
  a.techoDbtp = -1.5f;
  const std::vector<float> fuente = tono(0.5, -20.0);

  olp::CadenaDeAire c1(TASA);
  c1.ajustes(a);
  std::vector<float> copia = fuente;
  std::vector<float> salida(copia.size(), 0.0f);
  olp::FuenteDeAire f;
  f.muestras = copia.data();
  f.esMusica = false;
  c1.procesar({f}, salida.data(), copia.size() / 2, 2);

  // El mismo buffer como fuente y como salida: tiene que dar lo mismo, no silencio.
  olp::CadenaDeAire c2(TASA);
  c2.ajustes(a);
  std::vector<float> mismo = fuente;
  olp::FuenteDeAire g;
  g.muestras = mismo.data();
  g.esMusica = false;
  c2.procesar({g}, mismo.data(), mismo.size() / 2, 2);

  float picoMismo = 0.0f;
  for (float v : mismo) picoMismo = std::fmax(picoMismo, std::fabs(v));
  float peor = 0.0f;
  for (size_t i = 0; i < salida.size() && i < mismo.size(); i++)
    peor = std::fmax(peor, std::fabs(salida[i] - mismo[i]));
  std::printf("  mismo buffer como fuente y salida: pico %.4f, diferencia con dos buffers %.2e\n",
              picoMismo, peor);
  VERIF(picoMismo > 0.01f, "usar el mismo buffer no devuelve silencio");
  VERIF(peor < 1e-6f, "y da exactamente lo mismo que con dos buffers");
}

int main() {
  std::printf("cadena de aire:\n");
  sumaConGanancias();
  atenuacionPorVoz();
  limitadorYtecho();
  ajusteDeSonoridad();
  bajadaAmpliaYGananciaFijada();
  mismaEntradaYSalida();
  std::printf("%d pruebas, %d fallidas\n", total, fallidas);
  return fallidas == 0 ? 0 : 1;
}

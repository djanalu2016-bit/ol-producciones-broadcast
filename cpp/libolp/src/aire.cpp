#include <olp/aire.h>

#include <cmath>
#include <vector>

namespace olp {
namespace {

const double PI = 3.14159265358979323846;

double deDbLocal(double db) { return db <= -120.0 ? 0.0 : std::pow(10.0, db / 20.0); }

// Las mismas cuatro fases del medidor, para estimar el pico entre muestras.
const int TAP = 33;
const int FASES = 4;
struct Banco {
  double c[FASES][TAP];
  Banco() {
    for (int f = 0; f < FASES; f++) {
      const double desfase = (double)f / FASES;
      double suma = 0.0;
      for (int k = 0; k < TAP; k++) {
        const double t = (double)k - (TAP - 1) / 2.0 - desfase;
        const double sinc = (std::fabs(t) < 1e-9) ? 1.0 : std::sin(PI * t) / (PI * t);
        const double ang = 2.0 * PI * (k + 0.5) / TAP;
        const double w = 0.42 - 0.5 * std::cos(ang) + 0.08 * std::cos(2.0 * ang);
        c[f][k] = sinc * w;
        suma += c[f][k];
      }
      for (int k = 0; k < TAP; k++) c[f][k] /= suma;
    }
  }
};
const Banco& banco() {
  static Banco b;
  return b;
}

}  // namespace

CadenaDeAire::CadenaDeAire(int tasa)
    : medidor_(tasa), medidorEntrada_(tasa), tasa_(tasa < 8000 ? 48000 : tasa) {
  reiniciar();
}

void CadenaDeAire::reiniciar() {
  medidor_ = MedidorSonoridad(tasa_);
  medidorEntrada_ = MedidorSonoridad(tasa_);
  gananciaAjusteDb_ = 0.0;
  reduccionDb_ = 0.0;
  atenuacion_ = 0.0f;
  historiaGanancia_.clear();
  historiaPos_ = 0;
  retardo_.clear();
  retardoPos_ = 0;
  minimos_.clear();
  env_ = 1.0;
}

EstadoDeAire CadenaDeAire::estado() const {
  EstadoDeAire e;
  e.gananciaAjusteDb = (float)gananciaAjusteDb_;
  e.reduccionLimitadorDb = (float)reduccionDb_;
  e.sonoridad = medidor_.leer();
  return e;
}

float CadenaDeAire::gananciaPara(float lufsDelPrograma) const {
  if (lufsDelPrograma <= -119.0f) return 0.0f;  // silencio: no se toca nada
  double g = (double)ajustes_.objetivoLufs - (double)lufsDelPrograma;
  if (g > ajustes_.rangoSubidaDb) g = ajustes_.rangoSubidaDb;
  if (g < -ajustes_.rangoBajadaDb) g = -ajustes_.rangoBajadaDb;
  return (float)g;
}

float CadenaDeAire::fijarGananciaDePrograma(float lufsDelPrograma) {
  gananciaAjusteDb_ = gananciaPara(lufsDelPrograma);
  return (float)gananciaAjusteDb_;
}

void CadenaDeAire::limitar(float* muestras, size_t marcos, int canales) {
  // Se apunta un décimo y medio de dB abajo del techo: la estimación entre muestras no es exacta y
  // así lo medido a la salida queda por debajo del número pedido, no un centésimo arriba.
  const double techo = deDbLocal(ajustes_.techoDbtp - 0.15f);
  const double cerca = techo * 0.5;  // más abajo de esto no hace falta mirar entre muestras
  const int anticipacion = (int)(ajustes_.anticipacionMs * tasa_ / 1000.0) + 1;
  if ((int)historiaGanancia_.size() != anticipacion) {
    historiaGanancia_.assign((size_t)anticipacion, 1.0);
    historiaPos_ = 0;
    retardo_.assign((size_t)anticipacion * (size_t)canales, 0.0f);
    retardoPos_ = 0;
    minimos_.clear();
  }
  const Banco& b = banco();
  const double liberacion = 1.0 - std::exp(-1.0 / (0.100 * tasa_));  // 100 ms para soltar
  for (size_t i = 0; i < marcos; i++) {
    double pico = 0.0;
    for (int c = 0; c < canales; c++) {
      const double v = std::fabs((double)muestras[i * canales + c]);
      if (v > pico) pico = v;
    }
    // Si la muestra está cerca del techo, se mira también entre muestras.
    if (pico > cerca) {
      for (int c = 0; c < canales; c++) {
        for (int f = 1; f < FASES; f++) {
          double s = 0.0;
          for (int k = 0; k < TAP; k++) {
            const size_t j = i - (size_t)k;
            if (j > i) break;
            s += b.c[f][k] * retardo_[((retardoPos_ + (size_t)anticipacion - 1 - k) % (size_t)anticipacion) * (size_t)canales + c];
          }
          if (std::fabs(s) > pico) pico = std::fabs(s);
        }
      }
    }
    const double necesaria = (pico > techo && pico > 0.0) ? techo / pico : 1.0;

    // Mínimo corredizo de la ventana de anticipación (cola monótona): la ganancia ya está abajo
    // cuando el pico llega a la salida.
    while (!minimos_.empty() && minimos_.back().second >= necesaria) minimos_.pop_back();
    minimos_.push_back({historiaPos_, necesaria});
    historiaGanancia_[historiaPos_] = necesaria;
    retardoPos_ = (retardoPos_ + 1) % (size_t)anticipacion;
    historiaPos_ = (historiaPos_ + 1) % (size_t)anticipacion;
    while (minimos_.front().first == historiaPos_) minimos_.pop_front();
    const double minimo = minimos_.empty() ? 1.0 : minimos_.front().second;

    if (minimo < env_) env_ = minimo;
    else if (minimo < env_ + liberacion) env_ = minimo;
    else env_ += liberacion;

    for (int c = 0; c < canales; c++) {
      const size_t atraso = (retardoPos_ + (size_t)anticipacion - 1) % (size_t)anticipacion;
      float* celda = &retardo_[atraso * (size_t)canales + c];
      const float entrada = muestras[i * canales + c];
      muestras[i * canales + c] = (float)((double)*celda * env_);
      *celda = entrada;
    }
    const double reduccion = env_ > 0.0 ? -20.0 * std::log10(env_) : 120.0;
    reduccionDb_ = reduccion > reduccionDb_ ? reduccion : reduccionDb_ * 0.999;
  }
}

void CadenaDeAire::procesador(const AjustesMultibanda& a) {
  if (!procesador_.activo() && procesador_.abrir(tasa_) == false) return;
  procesador_.ajustes(a);
}

void CadenaDeAire::procesar(const std::vector<FuenteDeAire>& fuentes, float* salida, size_t marcos,
                            int canales) {
  if (salida == nullptr || marcos == 0 || canales <= 0) return;
  const size_t n = marcos * (size_t)canales;

  // La mezcla se arma en un buffer propio y recien al final se copia a la salida. Si se limpiara la
  // salida primero y alguna fuente apuntara al mismo lugar, se estaria leyendo lo que se acaba de
  // borrar: saldria silencio, el servidor lo aceptaria igual y nadie se enteraria.
  if (mezcla_.size() < n) mezcla_.resize(n);
  float* mezcla = mezcla_.data();
  for (size_t i = 0; i < n; i++) mezcla[i] = 0.0f;

  // 1. Suma de las fuentes con su ganancia, con la musica atenuada si hay voz.
  for (const FuenteDeAire& f : fuentes) {
    if (f.muestras == nullptr || f.silenciada) continue;
    double g = deDbLocal(f.gananciaDb);
    if (f.esMusica) g *= deDbLocal(ajustes_.atenuacionMusicaDb * atenuacion_);
    for (size_t i = 0; i < n; i++) mezcla[i] += (float)(f.muestras[i] * g);
  }

  if (ajustes_.soloSuma) {
    // Manda la cadena de Rubén: acá sólo se suma y se mide. Medir no procesa.
    medidorEntrada_.agregar(mezcla, marcos, canales);
    medidor_.agregar(mezcla, marcos, canales);
    for (size_t i = 0; i < n; i++) salida[i] = mezcla[i];
    return;
  }

  // 1.5 Procesador multibanda: comprime por bandas y da carácter. Va acá, después de la suma y
  // antes de medir, para que el ajuste de sonoridad mida lo que realmente va a salir.
  procesador_.procesar(mezcla, marcos, canales);

  // 2. Ajuste de sonoridad del programa: lento, con rango acotado y medido sobre la mezcla, no
  // sobre la salida. Si se midiera la salida, el ajuste se perseguiria a si mismo.
  medidorEntrada_.agregar(mezcla, marcos, canales);
  if (ajustes_.ajusteDeSonoridad && medidorEntrada_.bloques() >= 4) {
    const double querida = (double)gananciaPara(medidorEntrada_.integradaLufs());
    const double paso = ajustes_.velocidadAjusteDbPorSeg * (double)marcos / (double)tasa_;
    const double falta = querida - gananciaAjusteDb_;
    if (std::fabs(falta) <= paso) gananciaAjusteDb_ = querida;
    else gananciaAjusteDb_ += (falta > 0 ? paso : -paso);
  }
  const float gAjuste = (float)deDbLocal(gananciaAjusteDb_);
  for (size_t i = 0; i < n; i++) mezcla[i] *= gAjuste;

  // 3. Una sola etapa de limitacion, con techo de pico real.
  limitar(mezcla, marcos, canales);

  // 4. Medicion de lo que sale.
  medidor_.agregar(mezcla, marcos, canales);

  // 5. A la salida.
  for (size_t i = 0; i < n; i++) salida[i] = mezcla[i];
}

}  // namespace olp

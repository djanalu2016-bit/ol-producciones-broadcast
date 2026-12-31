#include <olp/retransmision.h>
#include <olp/flujo_http.h>
#include <olp/lector_flujo.h>
#include <olp/registro.h>

#include <chrono>
#include <cmath>
#include <cstring>

extern "C" {
void* olp_mp3_flujo_abrir(void);
void olp_mp3_flujo_cerrar(void* maneja);
int olp_mp3_flujo_decodificar(void* maneja, const unsigned char* datos, int largo, float* salida,
                              int maxMuestras, int* canales, int* hz, int* consumidos);
}

namespace olp {
namespace {
const int kFrecuencia = 44100;
// Tope de la cola: unos 8 segundos. Si el motor no la vacía (aire detenido), no crece sin fin.
const size_t kMaxMuestras = (size_t)kFrecuencia * 2 * 8;
}  // namespace

RetransmisionAudio::~RetransmisionAudio() { cerrar(); }

std::string RetransmisionAudio::titulo() const
{
  std::lock_guard<std::mutex> g(candado_);
  return titulo_;
}

std::string RetransmisionAudio::estado() const
{
  std::lock_guard<std::mutex> g(candado_);
  return estado_;
}

bool RetransmisionAudio::abrir(const std::string& url, int timeoutMs, std::string& error)
{
  if (url.empty()) { error = "la retransmisión no tiene dirección"; return false; }
  if (url.compare(0, 7, "http://") != 0 && url.compare(0, 8, "https://") != 0) {
    error = "la dirección tiene que empezar con http o https";
    return false;
  }
  cerrar();
  {
    std::lock_guard<std::mutex> g(candado_);
    url_ = url;
    estado_ = "conectando";
    titulo_.clear();
    cola_.clear();
    colaLeida_ = 0;
  }
  corriendo_ = true;
  hilo_ = std::thread(&RetransmisionAudio::hilo, this);
  return true;
}

void RetransmisionAudio::cerrar()
{
  corriendo_ = false;
  if (hilo_.joinable()) hilo_.join();
  std::lock_guard<std::mutex> g(candado_);
  estado_ = "cortada";
  cola_.clear();
  colaLeida_ = 0;
}

void RetransmisionAudio::guardar(const float* datos, int fotogramas)
{
  if (fotogramas <= 0) return;
  std::lock_guard<std::mutex> g(candado_);
  // Se descarta lo ya leído para que la cola no crezca.
  if (colaLeida_ > 0 && colaLeida_ >= cola_.size()) { cola_.clear(); colaLeida_ = 0; }
  if (cola_.size() + (size_t)fotogramas * 2 > kMaxMuestras) return;  // aire detenido: no se acumula
  cola_.insert(cola_.end(), datos, datos + (size_t)fotogramas * 2);
}

int RetransmisionAudio::sacar(float* destino, int fotogramas)
{
  if (!destino || fotogramas <= 0) return 0;
  std::lock_guard<std::mutex> g(candado_);
  const size_t disponibles = cola_.size() >= colaLeida_ ? (cola_.size() - colaLeida_) / 2 : 0;
  const size_t tomo = disponibles < (size_t)fotogramas ? disponibles : (size_t)fotogramas;
  if (tomo == 0) return 0;
  std::memcpy(destino, cola_.data() + colaLeida_, tomo * 2 * sizeof(float));
  colaLeida_ += tomo * 2;
  if (colaLeida_ >= cola_.size()) { cola_.clear(); colaLeida_ = 0; }
  return (int)tomo;
}

void RetransmisionAudio::hilo()
{
  void* dec = olp_mp3_flujo_abrir();
  std::vector<float> muestras(8192 * 2);
  std::vector<unsigned char> trozos;
  auto ultimoIntento = std::chrono::steady_clock::now();
  bool primera = true;
  while (corriendo_) {
    std::string url;
    {
      std::lock_guard<std::mutex> g(candado_);
      url = url_;
      if (!primera) estado_ = "reconectando";
    }
    primera = false;
    FlujoHttp con;
    std::string error;
    if (!con.abrir(url, 8000, error)) {
      {
        std::lock_guard<std::mutex> g(candado_);
        estado_ = "reconectando";
      }
      anotar("retransmisión: no se pudo conectar (" + error + "), reintento en 5 segundos");
      for (int i = 0; i < 50 && corriendo_; i++)
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
      continue;
    }
    {
      std::lock_guard<std::mutex> g(candado_);
      estado_ = "conectada";
    }
    LectorFlujo lector;
    while (corriendo_ && con.leer(trozos)) {
      lector.agregar(trozos.data(), trozos.size());
      for (;;) {
        std::vector<unsigned char> marco;
        if (!lector.siguienteMarco(marco)) break;
        int canales = 0, hz = 0, consumidos = 0;
        const int muestrasPorCanal = olp_mp3_flujo_decodificar(
            dec, marco.data(), (int)marco.size(), muestras.data(), 8192, &canales, &hz, &consumidos);
        if (muestrasPorCanal > 0 && canales > 0) {
          // Mono a estéreo y, si la emisora no está en 44100, se estira o se acorta por interpolación.
          std::vector<float> estereo((size_t)muestrasPorCanal * 2);
          for (int i = 0; i < muestrasPorCanal; i++) {
            const float v = canales == 1 ? muestras[i] : muestras[(size_t)i * 2];
            const float d = canales == 1 ? v : muestras[(size_t)i * 2 + 1];
            estereo[(size_t)i * 2] = v;
            estereo[(size_t)i * 2 + 1] = d;
          }
          if (hz > 0 && hz != kFrecuencia) {
            const double paso = (double)hz / kFrecuencia;
            const int destino = (int)(muestrasPorCanal / paso);
            std::vector<float> re((size_t)destino * 2);
            for (int i = 0; i < destino; i++) {
              const double pos = i * paso;
              const int a = (int)pos;
              const int b = a + 1 < muestrasPorCanal ? a + 1 : a;
              const double f = pos - a;
              for (int c = 0; c < 2; c++)
                re[(size_t)i * 2 + c] = (float)(estereo[(size_t)a * 2 + c] * (1 - f) + estereo[(size_t)b * 2 + c] * f);
            }
            guardar(re.data(), destino);
          } else {
            guardar(estereo.data(), muestrasPorCanal);
          }
        }
        const std::string t = lector.titulo();
        if (!t.empty()) {
          std::lock_guard<std::mutex> g(candado_);
          titulo_ = t;
        }
      }
    }
    if (!corriendo_) break;
    anotar("retransmisión: se cortó la emisora, reintento en 5 segundos");
    {
      std::lock_guard<std::mutex> g(candado_);
      estado_ = "reconectando";
    }
    for (int i = 0; i < 50 && corriendo_; i++) std::this_thread::sleep_for(std::chrono::milliseconds(100));
    (void)ultimoIntento;
  }
  olp_mp3_flujo_cerrar(dec);
}

}  // namespace olp

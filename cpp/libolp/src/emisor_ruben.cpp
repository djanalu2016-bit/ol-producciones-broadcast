// Emisor de aire sobre el transporte de Servicios de Radio.
// La cadena es la de él: nuestro LAME entrega el MP3, acá se encola, un hilo lo escribe en una
// tubería y su bomba (srb_enc_session_pump_fd) lo manda al servidor por su socket.
// Nada de esto toca el hilo de aire: enviar() solo copia al anillo.
#include <olp/emisor_ruben.h>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <cstring>
#include <mutex>
#include <thread>
#include <vector>

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <fcntl.h>
#include <io.h>
#else
#include <csignal>
#include <fcntl.h>
#include <unistd.h>
#endif

// Su biblioteca, compilada en esta misma.
extern "C" {
void* srb_enc_session_create();
void srb_enc_session_close(void* ptr);
void srb_enc_session_destroy(void* ptr);
int srb_enc_session_is_connected(void* ptr);
int srb_enc_session_open(void* ptr, const char* host, int port, int shoutcast,
    const char* user, const char* password, const char* mount,
    const char* name, const char* content_type,
    int bitrate, int sample_rate, int channels,
    unsigned connect_timeout_ms, unsigned io_timeout_ms,
    int* http_code, char* err, std::size_t err_size);
int srb_enc_session_pump_fd(void* ptr, intptr_t fd,
    int (*observe)(const unsigned char*, std::size_t), unsigned long* error);
int srb_enc_metadata_update(int shoutcast, const char* host, int port,
    const char* user, const char* password, const char* mount, const char* title,
    unsigned timeout_ms, char* err, std::size_t err_size);
}

namespace olp {
namespace {

const std::size_t kTrozo = 4096;             // lo que se escribe de una vez en la tubería
const std::size_t kAnillo = 512 * 1024;      // ~30 s a 128 kbps: aguanta un hipo de red
const int kTuberia = 1 << 20;                // 1 MB de tubería

void ignorarTuberiaRota() {
#if !defined(_WIN32)
  static std::once_flag una;
  std::call_once(una, [] { std::signal(SIGPIPE, SIG_IGN); });
#endif
}

bool abrirTuberia(int* lectura, int* escritura) {
#if defined(_WIN32)
  int fds[2] = {-1, -1};
  if (_pipe(fds, kTuberia, _O_BINARY) != 0) return false;
#else
  int fds[2] = {-1, -1};
  if (pipe(fds) != 0) return false;
#endif
  *lectura = fds[0];
  *escritura = fds[1];
  return true;
}

void cerrarFd(int fd) {
  if (fd < 0) return;
#if defined(_WIN32)
  _close(fd);
#else
  ::close(fd);
#endif
}

long escribirFd(int fd, const unsigned char* datos, std::size_t cuantos) {
#if defined(_WIN32)
  return _write(fd, datos, static_cast<unsigned int>(cuantos));
#else
  return static_cast<long>(::write(fd, datos, cuantos));
#endif
}

}  // namespace

struct EmisorRuben::Nucleo {
  EmisorRubenCfg cfg;
  void* sesion = nullptr;
  int fdLectura = -1;
  int fdEscritura = -1;

  std::mutex candado;
  std::condition_variable despierto;
  std::vector<unsigned char> anillo;
  std::size_t cabeza = 0, cuenta = 0;
  bool corriendo = false;
  bool cerrando = false;

  std::atomic<bool> conectado{false};
  std::atomic<bool> cayo{false};
  std::atomic<bool> bombaMuerta{false};
  std::atomic<bool> escritorMuerto{false};
  std::atomic<long> enviados{0};
  std::atomic<long> descartados{0};
  std::string motivo;
  std::thread hiloEscritor;
  std::thread hiloBomba;

  std::size_t sacar(std::vector<unsigned char>& destino) {
    const std::size_t cuantos = std::min(kTrozo, cuenta);
    if (!cuantos) return 0;
    const std::size_t primero = std::min(cuantos, anillo.size() - cabeza);
    std::memcpy(destino.data(), anillo.data() + cabeza, primero);
    if (cuantos > primero) std::memcpy(destino.data() + primero, anillo.data(), cuantos - primero);
    cabeza = (cabeza + cuantos) % anillo.size();
    cuenta -= cuantos;
    return cuantos;
  }
};

namespace {

// Escribe en la tubería lo que haya en el anillo. Si la tubería se traba, se traba acá y no en el
// aire; cuando la bomba muere cierra la lectura, esta escritura falla y el hilo sale.
void hiloEscritor(std::shared_ptr<EmisorRuben::Nucleo> n) {
  std::vector<unsigned char> trozo(kTrozo);
  for (;;) {
    std::size_t cuantos = 0;
    int fd = -1;
    {
      std::unique_lock<std::mutex> g(n->candado);
      if (!n->cuenta) {
        if (!n->corriendo) break;
        n->despierto.wait_for(g, std::chrono::milliseconds(20));
        continue;
      }
      if (!n->corriendo) break;
      cuantos = n->sacar(trozo);
      fd = n->fdEscritura;
    }
    if (!cuantos || fd < 0) break;
    if (escribirFd(fd, trozo.data(), cuantos) < 0) break;
  }
  // Es el único que usa la escritura: la cierra él.
  {
    std::lock_guard<std::mutex> g(n->candado);
    if (n->fdEscritura >= 0) { cerrarFd(n->fdEscritura); n->fdEscritura = -1; }
  }
  n->escritorMuerto = true;
  n->despierto.notify_all();
}

void hiloBomba(std::shared_ptr<EmisorRuben::Nucleo> n) {
  unsigned long error = 0;
  const int resultado = srb_enc_session_pump_fd(
      n->sesion, static_cast<intptr_t>(n->fdLectura), nullptr, &error);
  {
    std::lock_guard<std::mutex> g(n->candado);
    if (!n->cerrando) {
      n->motivo = resultado < 0 ? "se cortó la conexión con el servidor"
                                : "el servidor cerró la conexión";
      n->cayo = true;
    }
    n->corriendo = false;
    // Cerrar la lectura destraba al escritor si quedó esperando lugar en la tubería.
    if (n->fdLectura >= 0) { cerrarFd(n->fdLectura); n->fdLectura = -1; }
  }
  n->conectado = false;
  n->bombaMuerta = true;
  n->despierto.notify_all();
}

bool esperar(std::atomic<bool>& bandera, int milisegundos) {
  for (int i = 0; i < milisegundos / 10; ++i) {
    if (bandera.load()) return true;
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
  }
  return bandera.load();
}

}  // namespace

EmisorRuben::EmisorRuben() = default;

EmisorRuben::~EmisorRuben() { cerrar(); }

bool EmisorRuben::abrir(const EmisorRubenCfg& cfg, std::string& error) {
  cerrar();
  ignorarTuberiaRota();
  auto n = std::make_shared<Nucleo>();
  n->cfg = cfg;
  n->anillo.assign(kAnillo, 0);

  if (!abrirTuberia(&n->fdLectura, &n->fdEscritura)) {
    error = "no se pudo preparar la tubería de envío";
    return false;
  }
  n->sesion = srb_enc_session_create();
  if (!n->sesion) {
    cerrarFd(n->fdLectura);
    cerrarFd(n->fdEscritura);
    error = "no se pudo crear la sesión de encoder";
    return false;
  }

  int codigo = 0;
  char detalle[256] = {0};
  const int r = srb_enc_session_open(n->sesion, cfg.servidor.c_str(), cfg.puerto,
      cfg.shoutcast ? 1 : 0, cfg.usuario.c_str(), cfg.clave.c_str(), cfg.montaje.c_str(),
      cfg.nombre.c_str(), cfg.tipoDeAudio.c_str(), cfg.kbps, cfg.frecuencia, cfg.canales,
      cfg.esperaConexionMs, cfg.esperaEnvioMs, &codigo, detalle, sizeof(detalle));
  if (r != 0) {
    if (r == 5) {
      error = "el servidor rechazó la conexión";
      if (codigo == 401 || codigo == 403) error += ": la clave no es la correcta";
      else if (codigo == 404) error += ": el punto de montaje no existe";
      else if (codigo > 0) error += " (código " + std::to_string(codigo) + ")";
    } else {
      error = "no se pudo llegar al servidor";
      if (detalle[0]) error += ": " + std::string(detalle);
    }
    srb_enc_session_destroy(n->sesion);
    cerrarFd(n->fdLectura);
    cerrarFd(n->fdEscritura);
    return false;
  }

  {
    std::lock_guard<std::mutex> g(n->candado);
    n->corriendo = true;
  }
  n->conectado = true;
  n->hiloBomba = std::thread(hiloBomba, n);
  n->hiloEscritor = std::thread(hiloEscritor, n);
  nucleo_ = n;
  return true;
}

void EmisorRuben::cerrar() {
  auto n = nucleo_;
  nucleo_.reset();
  if (!n) return;
  std::thread escritor, bomba;
  {
    std::lock_guard<std::mutex> g(n->candado);
    n->cerrando = true;
    n->corriendo = false;
    if (n->sesion) srb_enc_session_close(n->sesion);   // cierra el socket: destraba el envío
    escritor = std::move(n->hiloEscritor);
    bomba = std::move(n->hiloBomba);
  }
  n->despierto.notify_all();

  // La bomba muere sola: el socket cerrado le corta el envío y, si estaba esperando audio, el
  // escritor ya no va a escribir más. Después el escritor sale y cierra su punta.
  const bool murioBomba = esperar(n->bombaMuerta, 2000);
  if (murioBomba && !n->escritorMuerto.load()) n->despierto.notify_all();
  const bool murioEscritor = esperar(n->escritorMuerto, 1500);

  if (bomba.joinable()) { if (murioBomba) bomba.join(); else bomba.detach(); }
  if (escritor.joinable()) { if (murioEscritor) escritor.join(); else escritor.detach(); }

  std::lock_guard<std::mutex> g(n->candado);
  if (murioBomba) {
    if (n->sesion) { srb_enc_session_destroy(n->sesion); n->sesion = nullptr; }
  }
  if (murioEscritor && n->fdEscritura >= 0) { cerrarFd(n->fdEscritura); n->fdEscritura = -1; }
  if (murioBomba && n->fdLectura >= 0) { cerrarFd(n->fdLectura); n->fdLectura = -1; }
  n->conectado = false;
}

bool EmisorRuben::abierto() const { return nucleo_ != nullptr; }

bool EmisorRuben::conectado() const {
  auto n = nucleo_;
  return n && n->conectado.load() && n->sesion && srb_enc_session_is_connected(n->sesion) != 0;
}

bool EmisorRuben::seCayo() {
  auto n = nucleo_;
  return n && n->cayo.exchange(false);
}

std::string EmisorRuben::motivo() const {
  auto n = nucleo_;
  if (!n) return std::string();
  std::lock_guard<std::mutex> g(n->candado);
  return n->motivo;
}

void EmisorRuben::enviar(const unsigned char* datos, std::size_t cuantos) {
  auto n = nucleo_;
  if (!n || !datos || !cuantos) return;
  if (n->bombaMuerta.load() || !n->conectado.load()) return;
  bool entro = false;
  {
    std::lock_guard<std::mutex> g(n->candado);
    if (!n->corriendo) return;
    if (n->cuenta + cuantos <= n->anillo.size()) {
      const std::size_t fin = (n->cabeza + n->cuenta) % n->anillo.size();
      const std::size_t primero = std::min(cuantos, n->anillo.size() - fin);
      std::memcpy(n->anillo.data() + fin, datos, primero);
      if (cuantos > primero) std::memcpy(n->anillo.data(), datos + primero, cuantos - primero);
      n->cuenta += cuantos;
      entro = true;
    } else {
      n->descartados.fetch_add(1);
    }
  }
  if (entro) {
    n->enviados.fetch_add(static_cast<long>(cuantos));
    n->despierto.notify_one();
  }
}

void EmisorRuben::actualizarMetadata(const std::string& titulo) {
  auto n = nucleo_;
  if (!n || titulo.empty()) return;
  const EmisorRubenCfg cfg = n->cfg;
  std::thread([cfg, titulo] {
    char detalle[256] = {0};
    srb_enc_metadata_update(cfg.shoutcast ? 1 : 0, cfg.servidor.c_str(), cfg.puerto,
        cfg.usuario.c_str(), cfg.clave.c_str(), cfg.montaje.c_str(), titulo.c_str(),
        cfg.esperaConexionMs, detalle, sizeof(detalle));
  }).detach();
}

long EmisorRuben::bytesEnviados() const {
  auto n = nucleo_;
  return n ? n->enviados.load() : 0;
}

long EmisorRuben::bloquesDescartados() const {
  auto n = nucleo_;
  return n ? n->descartados.load() : 0;
}

}  // namespace olp

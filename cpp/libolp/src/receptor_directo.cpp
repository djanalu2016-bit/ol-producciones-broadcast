#include <olp/receptor_directo.h>

#include <olp/json.h>
#include <olp/servidor_directo.h>

#include <chrono>
#include <cstring>
#include <mutex>
#include <thread>
#include <vector>

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <unistd.h>
#endif

namespace olp {
namespace {

#ifdef _WIN32
using Socket = SOCKET;
const Socket MALO = INVALID_SOCKET;
void cerrar(Socket s) { if (s != MALO) { shutdown(s, SD_BOTH); closesocket(s); } }
void iniciarRedes() { static bool h = false; if (!h) { WSADATA d; WSAStartup(MAKEWORD(2, 2), &d); h = true; } }
#else
using Socket = int;
const Socket MALO = -1;
void cerrar(Socket s) { if (s != MALO) { shutdown(s, SHUT_RDWR); ::close(s); } }
void iniciarRedes() {}
#endif

bool enviarTodo(Socket s, const void* datos, size_t cuantos) {
  const char* p = (const char*)datos;
  while (cuantos > 0) {
#ifdef _WIN32
    int n = send(s, p, (int)cuantos, 0);
#else
    int n = (int)send(s, p, cuantos, MSG_NOSIGNAL);
#endif
    if (n <= 0) return false;
    p += n;
    cuantos -= (size_t)n;
  }
  return true;
}

bool recibirTodo(Socket s, void* datos, size_t cuantos) {
  char* p = (char*)datos;
  while (cuantos > 0) {
    int n = (int)recv(s, p, (int)cuantos, 0);
    if (n <= 0) return false;
    p += n;
    cuantos -= (size_t)n;
  }
  return true;
}

bool enviarPaquete(Socket s, const void* datos, size_t cuantos) {
  if (cuantos == 0 || cuantos > (size_t)MAX_PAQUETE_DIRECTO) return false;
  unsigned char cabecera[2] = {(unsigned char)((cuantos >> 8) & 0xFF), (unsigned char)(cuantos & 0xFF)};
  return enviarTodo(s, cabecera, 2) && enviarTodo(s, datos, cuantos);
}

bool recibirPaquete(Socket s, std::vector<unsigned char>& salida) {
  unsigned char cabecera[2];
  if (!recibirTodo(s, cabecera, 2)) return false;
  size_t largo = ((size_t)cabecera[0] << 8) | cabecera[1];
  if (largo == 0 || largo > (size_t)MAX_PAQUETE_DIRECTO) return false;
  salida.resize(largo);
  return recibirTodo(s, salida.data(), largo);
}

long long ahoraMs() {
  using namespace std::chrono;
  return (long long)duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
}

}  // namespace

class ReceptorDirecto::Privado {
 public:
  ReceptorDirectoCfg cfg;
  AlRecibir alRecibir;
  Aviso aviso;
  Socket s = MALO;
  std::thread hilo;
  std::atomic<bool> corriendo{false};
  std::atomic<long long> desfase{0};
  mutable std::mutex candado;
  std::string estado = "desconectado";

  void decir(const std::string& t) {
    Aviso a = aviso;
    if (a) a(t);
  }
  void ponerEstado(const std::string& t) {
    std::lock_guard<std::mutex> g(candado);
    estado = t;
  }
  void bucle();
  void parar();
  ~Privado() { parar(); }
};

void ReceptorDirecto::Privado::bucle() {
  std::vector<unsigned char> paquete;
  while (corriendo.load()) {
    if (!recibirPaquete(s, paquete)) break;
    long long utc = 0;
    if (esPaqueteDeReloj(paquete.data(), paquete.size(), &utc)) {
      if (utc > 0) {
        using namespace std::chrono;
        const long long aqui = (long long)duration_cast<microseconds>(system_clock::now().time_since_epoch()).count();
        desfase.store(utc - aqui);
      }
      continue;
    }
    AlRecibir cb = alRecibir;
    if (cb) cb(paquete.data(), paquete.size());
  }
  corriendo.store(false);
  ponerEstado("se cortó la conexión con la estación");
  decir("receptor directo: se cortó la conexión");
}

void ReceptorDirecto::Privado::parar() {
  if (corriendo.exchange(false)) {
    cerrar(s);
    s = MALO;
    if (hilo.joinable()) hilo.join();
  } else if (hilo.joinable()) {
    hilo.join();
  }
  cerrar(s);
  s = MALO;
}

ReceptorDirecto::ReceptorDirecto() : p_(new Privado()) {}
ReceptorDirecto::~ReceptorDirecto() { desconectar(); }

bool ReceptorDirecto::conectar(const ReceptorDirectoCfg& cfg, AlRecibir alRecibir, Aviso aviso,
                               std::string& error) {
  desconectar();
  p_->cfg = cfg;
  p_->alRecibir = std::move(alRecibir);
  p_->aviso = std::move(aviso);
  p_->desfase.store(0);
  if (!cfg.sinTls) {
    error = "el receptor con TLS todavía no está en esta versión";
    return false;
  }
  iniciarRedes();
  addrinfo pistas;
  memset(&pistas, 0, sizeof pistas);
  pistas.ai_family = AF_UNSPEC;
  pistas.ai_socktype = SOCK_STREAM;
  addrinfo* lista = nullptr;
  const std::string puerto = std::to_string(cfg.puerto);
  if (getaddrinfo(cfg.servidor.c_str(), puerto.c_str(), &pistas, &lista) != 0) {
    error = "no se encontró el servidor " + cfg.servidor;
    return false;
  }
  Socket s = MALO;
  for (addrinfo* a = lista; a != nullptr && s == MALO; a = a->ai_next) {
    Socket intento = socket(a->ai_family, a->ai_socktype, a->ai_protocol);
    if (intento == MALO) continue;
    if (connect(intento, a->ai_addr, (int)a->ai_addrlen) == 0) s = intento;
    else cerrar(intento);
  }
  freeaddrinfo(lista);
  if (s == MALO) {
    error = "no se pudo conectar con " + cfg.servidor + ":" + puerto;
    return false;
  }
  int uno = 1;
  setsockopt(s, IPPROTO_TCP, TCP_NODELAY, (const char*)&uno, sizeof uno);
  p_->s = s;

  Json pedido;
  pedido.type = Json::Object;
  Json u; u.type = Json::String; u.s = cfg.usuario; pedido.o["user"] = u;
  Json c; c.type = Json::String; c.s = cfg.clave; pedido.o["password"] = c;
  Json k; k.type = Json::Number; k.n = cfg.kbps; pedido.o["bitrate"] = k;
  if (cfg.pedirReloj) {
    Json r; r.type = Json::Bool; r.b = true; pedido.o["srb_clock_v1"] = r;
  }
  const std::string texto = pedido.dump();
  if (!enviarPaquete(s, texto.data(), texto.size())) {
    error = "no se pudo mandar la identificación a la estación";
    cerrar(s);
    p_->s = MALO;
    return false;
  }
  std::vector<unsigned char> respuesta;
  if (!recibirPaquete(s, respuesta)) {
    error = "la estación no contestó la identificación";
    cerrar(s);
    p_->s = MALO;
    return false;
  }
  const std::string r((const char*)respuesta.data(), respuesta.size());
  if (r.compare(0, 2, "OK") != 0) {
    error = "la estación rechazó el usuario, la clave o el bitrate";
    cerrar(s);
    p_->s = MALO;
    return false;
  }
  p_->corriendo.store(true);
  p_->ponerEstado("conectado");
  p_->decir("receptor directo: conectado a " + cfg.servidor + " a " + std::to_string(cfg.kbps) + " kbps");
  p_->hilo = std::thread([this] { p_->bucle(); });
  return true;
}

void ReceptorDirecto::desconectar() {
  if (!p_) return;
  p_->parar();
  p_->ponerEstado("desconectado");
}

bool ReceptorDirecto::conectado() const { return p_ && p_->corriendo.load(); }
long long ReceptorDirecto::desfaseMicrosegundos() const { return p_ ? p_->desfase.load() : 0; }
std::string ReceptorDirecto::estado() const {
  if (!p_) return "desconectado";
  std::lock_guard<std::mutex> g(p_->candado);
  return p_->estado;
}

}  // namespace olp

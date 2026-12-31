#include <olp/puente.h>

#include <chrono>
#include <cstdio>
#include <cstring>
#include <map>
#include <vector>

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <unistd.h>
#endif

namespace olp {
namespace puente {

std::string armarMarco(Tipo tipo, unsigned int canal, const void* datos, size_t cuantos) {
  std::string m;
  m.resize(CABECERA + cuantos);
  unsigned char* p = (unsigned char*)&m[0];
  p[0] = (unsigned char)tipo;
  p[1] = (unsigned char)((canal >> 24) & 0xFF);
  p[2] = (unsigned char)((canal >> 16) & 0xFF);
  p[3] = (unsigned char)((canal >> 8) & 0xFF);
  p[4] = (unsigned char)(canal & 0xFF);
  unsigned int n = (unsigned int)cuantos;
  p[5] = (unsigned char)((n >> 24) & 0xFF);
  p[6] = (unsigned char)((n >> 16) & 0xFF);
  p[7] = (unsigned char)((n >> 8) & 0xFF);
  p[8] = (unsigned char)(n & 0xFF);
  if (cuantos > 0 && datos != nullptr) memcpy(p + CABECERA, datos, cuantos);
  return m;
}

std::string armarMarco(Tipo tipo, unsigned int canal, const std::string& datos) {
  return armarMarco(tipo, canal, datos.data(), datos.size());
}

Marco leerMarco(const std::string& acumulado, size_t& usado, Tipo& tipo, unsigned int& canal,
                std::string& datos) {
  usado = 0;
  if (acumulado.size() < CABECERA) return Marco::Falta;
  const unsigned char* p = (const unsigned char*)acumulado.data();
  unsigned int c = ((unsigned int)p[1] << 24) | ((unsigned int)p[2] << 16) |
                   ((unsigned int)p[3] << 8) | (unsigned int)p[4];
  unsigned int n = ((unsigned int)p[5] << 24) | ((unsigned int)p[6] << 16) |
                   ((unsigned int)p[7] << 8) | (unsigned int)p[8];
  if (n > MAX_DATOS) return Marco::Roto;
  if (acumulado.size() < CABECERA + n) return Marco::Falta;
  unsigned char t = p[0];
  if (t < (unsigned char)Tipo::Abrir || t > (unsigned char)Tipo::LatidoOk) return Marco::Roto;
  tipo = (Tipo)t;
  canal = c;
  datos.assign(acumulado.data() + CABECERA, n);
  usado = CABECERA + n;
  return Marco::Listo;
}

bool partirDestino(const std::string& destino, std::string& host, int& puerto) {
  size_t dos = destino.rfind(':');
  if (dos == std::string::npos || dos == 0 || dos + 1 >= destino.size()) return false;
  host = destino.substr(0, dos);
  int n = 0;
  for (size_t i = dos + 1; i < destino.size(); ++i) {
    if (destino[i] < '0' || destino[i] > '9') return false;
    n = n * 10 + (destino[i] - '0');
    if (n > 65535) return false;
  }
  if (n <= 0) return false;
  puerto = n;
  return true;
}

std::string nombreDeTipo(Tipo tipo) {
  switch (tipo) {
    case Tipo::Abrir: return "abrir";
    case Tipo::Abierto: return "abierto";
    case Tipo::Falla: return "falla";
    case Tipo::Datos: return "datos";
    case Tipo::Cerrar: return "cerrar";
    case Tipo::Latido: return "latido";
    case Tipo::LatidoOk: return "latido-ok";
  }
  return "?";
}

}  // namespace puente

namespace {

using puente::CABECERA;
using puente::MAX_DATOS;
using puente::Tipo;

#ifdef _WIN32
using Socket = SOCKET;
const Socket INVALIDO = INVALID_SOCKET;
void cerrarSocket(Socket s) {
  if (s != INVALIDO) closesocket(s);
}
void iniciarRedes() {
  static bool hecho = false;
  if (!hecho) {
    WSADATA d;
    WSAStartup(MAKEWORD(2, 2), &d);
    hecho = true;
  }
}
void sinBloqueo(Socket s) {
  u_long uno = 1;
  ioctlsocket(s, FIONBIO, &uno);
}
bool enProgreso() {
  int e = WSAGetLastError();
  return e == WSAEWOULDBLOCK || e == WSAEINPROGRESS;
}
bool interrumpido() { return WSAGetLastError() == WSAEINTR; }
int enviarParte(Socket s, const char* p, size_t n) { return send(s, p, (int)n, 0); }
int recibirParte(Socket s, char* p, size_t n) { return recv(s, p, (int)n, 0); }
void ajustarSocket(Socket s) {
  BOOL uno = TRUE;
  setsockopt(s, IPPROTO_TCP, TCP_NODELAY, (const char*)&uno, sizeof uno);
  int espera = 8000;
  setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, (const char*)&espera, sizeof espera);
}
#else
using Socket = int;
const Socket INVALIDO = -1;
void cerrarSocket(Socket s) {
  if (s != INVALIDO) ::close(s);
}
void iniciarRedes() {}
void sinBloqueo(Socket s) {
  int f = fcntl(s, F_GETFL, 0);
  fcntl(s, F_SETFL, f | O_NONBLOCK);
}
bool enProgreso() { return errno == EWOULDBLOCK || errno == EINPROGRESS; }
bool interrumpido() { return errno == EINTR; }
int enviarParte(Socket s, const char* p, size_t n) { return (int)::send(s, p, n, MSG_NOSIGNAL); }
int recibirParte(Socket s, char* p, size_t n) { return (int)::recv(s, p, n, 0); }
void ajustarSocket(Socket s) {
  int uno = 1;
  setsockopt(s, IPPROTO_TCP, TCP_NODELAY, &uno, sizeof uno);
  int espera = 8000;
  setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, &espera, sizeof espera);
}
#include <cerrno>
#endif

// Espera a que alguno de estos sockets esté listo. Devuelve cuántos, 0 si venció el tiempo.
int esperar(const std::vector<Socket>& leer, const std::vector<Socket>& escribir, int segundos) {
  fd_set r, w;
  FD_ZERO(&r);
  FD_ZERO(&w);
  Socket tope = 0;
  for (Socket s : leer) {
    FD_SET(s, &r);
    if (s > tope) tope = s;
  }
  for (Socket s : escribir) {
    FD_SET(s, &w);
    if (s > tope) tope = s;
  }
  timeval tv;
  tv.tv_sec = segundos;
  tv.tv_usec = 0;
  int n = select((int)tope + 1, &r, &w, nullptr, &tv);
  if (n < 0 && interrumpido()) return 0;
  return n;
}

// Manda lo que se pueda del acumulado y deja el resto. Devuelve falso si el socket murió.
bool volcar(Socket s, std::string& salida) {
  while (!salida.empty()) {
    int n = enviarParte(s, salida.data(), salida.size());
    if (n > 0) {
      salida.erase(0, (size_t)n);
      continue;
    }
    if (n < 0 && enProgreso()) return true;
    return false;
  }
  return true;
}

// Abre una conexión TCP a host:puerto. Se queda sin bloqueo, como el resto.
bool abrirConexion(const std::string& host, int puerto, Socket& salida, std::string& motivo) {
  salida = INVALIDO;
  iniciarRedes();
  char textoPuerto[16];
  snprintf(textoPuerto, sizeof textoPuerto, "%d", puerto);
  addrinfo pistas;
  memset(&pistas, 0, sizeof pistas);
  pistas.ai_family = AF_UNSPEC;
  pistas.ai_socktype = SOCK_STREAM;
  addrinfo* lista = nullptr;
  if (getaddrinfo(host.c_str(), textoPuerto, &pistas, &lista) != 0) {
    motivo = "no se encontró " + host;
    return false;
  }
  bool quedo = false;
  for (addrinfo* a = lista; a != nullptr && !quedo; a = a->ai_next) {
    Socket s = socket(a->ai_family, a->ai_socktype, a->ai_protocol);
    if (s == INVALIDO) continue;
    ajustarSocket(s);
    sinBloqueo(s);
    int r = connect(s, a->ai_addr, (int)a->ai_addrlen);
    if (r != 0 && enProgreso()) {
      std::vector<Socket> w{s};
      if (esperar({}, w, 6) > 0) {
        int error = 0;
#ifdef _WIN32
        int largo = sizeof error;
        getsockopt(s, SOL_SOCKET, SO_ERROR, (char*)&error, &largo);
#else
        socklen_t largo = sizeof error;
        getsockopt(s, SOL_SOCKET, SO_ERROR, &error, &largo);
#endif
        r = error == 0 ? 0 : -1;
      }
    }
    if (r == 0) {
      salida = s;
      quedo = true;
    } else {
      cerrarSocket(s);
    }
  }
  freeaddrinfo(lista);
  if (!quedo) motivo = "no se pudo conectar a " + host + ":" + textoPuerto;
  return quedo;
}

long long ahoraMs() {
  using namespace std::chrono;
  return (long long)duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
}

void dormirMs(int ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }

}  // namespace

// Todo el estado de una conexión viva con el servidor del puente.
class PuentePrivado {
 public:
  Socket control = INVALIDO;
  std::string entrada, salida;
  struct Canal {
    Socket s = INVALIDO;
    std::string entrada, salida;
    bool esperandoApertura = false;
  };
  std::map<unsigned int, Canal> canales;
  void limpiar() {
    for (auto& c : canales) cerrarSocket(c.second.s);
    canales.clear();
    cerrarSocket(control);
    control = INVALIDO;
    entrada.clear();
    salida.clear();
  }
};

Puente::~Puente() { detener(); }

void Puente::avisar(const std::string& texto) {
  Aviso a = aviso_;
  if (a) a(texto);
}

void Puente::iniciar(const PuenteCfg& cfg, Aviso aviso) {
  detener();
  cfg_ = cfg;
  aviso_ = aviso;
  if (!cfg_.usar) {
    std::lock_guard<std::mutex> g(candado_);
    estado_ = "apagado";
    return;
  }
  if (cfg_.servidor.empty() || cfg_.puerto <= 0) {
    std::lock_guard<std::mutex> g(candado_);
    estado_ = "falta el servidor del puente";
    return;
  }
  andando_ = true;
  {
    std::lock_guard<std::mutex> g(candado_);
    estado_ = "conectando";
  }
  trabajador_ = std::thread([this] { hilo(); });
}

void Puente::detener() {
  if (!andando_ && !trabajador_.joinable()) {
    std::lock_guard<std::mutex> g(candado_);
    estado_ = "apagado";
    return;
  }
  andando_ = false;
  if (trabajador_.joinable()) trabajador_.join();
  conectado_ = false;
  canales_ = 0;
  std::lock_guard<std::mutex> g(candado_);
  estado_ = "apagado";
}

std::string Puente::estado() const {
  std::lock_guard<std::mutex> g(candado_);
  return estado_;
}

void Puente::caer(const std::string& motivo) {
  {
    std::lock_guard<std::mutex> g(candado_);
    estado_ = motivo;
  }
  avisar("puente: " + motivo);
}

void Puente::hilo() {
  int espera = 1;
  avisar("puente: se conecta a " + cfg_.servidor + ":" + std::to_string(cfg_.puerto) +
         " como estación " + cfg_.estacion);
  while (andando_) {
    PuentePrivado p;
    if (conectar(p)) {
      espera = 1;
      bucle(p);
      p.limpiar();
      conectado_ = false;
      canales_ = 0;
      if (!andando_) break;
    }
    p.limpiar();
    conectado_ = false;
    {
      std::lock_guard<std::mutex> g(candado_);
      estado_ = "reconectando";
    }
    avisar("puente: sin conexión, reintenta en " + std::to_string(espera) + " s");
    for (int i = 0; i < espera * 10 && andando_; ++i) dormirMs(100);
    espera = espera >= 15 ? 15 : espera * 2;
  }
  conectado_ = false;
  canales_ = 0;
  avisar("puente: detenido");
}

bool Puente::conectar(PuentePrivado& p) {
  Socket s = INVALIDO;
  std::string motivo;
  if (!abrirConexion(cfg_.servidor, cfg_.puerto, s, motivo)) {
    {
      std::lock_guard<std::mutex> g(candado_);
      estado_ = motivo;
    }
    avisar("puente: " + motivo);
    return false;
  }
  p.control = s;
  std::string saludo = std::string(puente::SALUDO_ESTACION) + " " + cfg_.estacion + " " + cfg_.clave;
  if (!cfg_.destino.empty()) saludo += " " + cfg_.destino;
  p.salida += saludo + "\n";
  if (!volcar(p.control, p.salida)) {
    {
      std::lock_guard<std::mutex> g(candado_);
      estado_ = "se cortó al saludar";
    }
    return false;
  }
  // Espera la respuesta del servidor, que es una línea.
  long long limite = ahoraMs() + 8000;
  while (andando_ && ahoraMs() < limite) {
    size_t fin = p.entrada.find('\n');
    if (fin != std::string::npos) {
      std::string linea = p.entrada.substr(0, fin);
      p.entrada.erase(0, fin + 1);
      if (!linea.empty() && linea.back() == '\r') linea.pop_back();
      if (linea.compare(0, 2, "OK") == 0) {
        conectado_ = true;
        {
          std::lock_guard<std::mutex> g(candado_);
          estado_ = "conectado";
        }
        avisar("puente: conectado al servidor como " + cfg_.estacion);
        return true;
      }
      std::string motivo2 = linea.compare(0, 2, "NO") == 0 ? linea.substr(2) : linea;
      {
        std::lock_guard<std::mutex> g(candado_);
        estado_ = "el servidor no aceptó: " + motivo2;
      }
      avisar("puente: el servidor no aceptó la estación: " + motivo2);
      return false;
    }
    std::vector<Socket> leer{s};
    if (esperar(leer, {}, 1) > 0) {
      char buf[1024];
      int n = recibirParte(s, buf, sizeof buf);
      if (n <= 0) {
        {
          std::lock_guard<std::mutex> g(candado_);
          estado_ = "el servidor cerró al saludar";
        }
        return false;
      }
      p.entrada.append(buf, (size_t)n);
    }
  }
  {
    std::lock_guard<std::mutex> g(candado_);
    estado_ = "el servidor no contestó el saludo";
  }
  return false;
}

void Puente::bucle(PuentePrivado& p) {
  long long ultimoLatido = ahoraMs();
  long long ultimoRecibido = ahoraMs();
  std::string hostLocal, motivo;
  int puertoLocal = 0;
  bool destinoOk = puente::partirDestino(cfg_.destino, hostLocal, puertoLocal);
  if (!destinoOk) {
    motivo = "el destino del puente no sirve: " + cfg_.destino;
    {
      std::lock_guard<std::mutex> g(candado_);
      estado_ = motivo;
    }
    avisar("puente: " + motivo);
    return;
  }

  while (andando_) {
    std::vector<Socket> leer{p.control}, escribir;
    if (!p.salida.empty()) escribir.push_back(p.control);
    for (auto& c : p.canales) {
      leer.push_back(c.second.s);
      if (!c.second.salida.empty()) escribir.push_back(c.second.s);
    }
    int listos = esperar(leer, escribir, 1);
    if (listos < 0) {
      caer("error de red");
      return;
    }

    // Sale lo que haya pendiente hacia el servidor.
    if (!volcar(p.control, p.salida)) {
      caer("se cortó con el servidor");
      return;
    }
    for (auto& c : p.canales) {
      if (!c.second.salida.empty() && !volcar(c.second.s, c.second.salida)) {
        p.salida += puente::armarMarco(Tipo::Cerrar, c.first, std::string());
        cerrarSocket(c.second.s);
        c.second.s = INVALIDO;
      }
    }

    if (listos > 0) {
      // Lo que llega del servidor.
      fd_set r;
      FD_ZERO(&r);
      FD_SET(p.control, &r);
      timeval cero{0, 0};
      if (select((int)p.control + 1, &r, nullptr, nullptr, &cero) > 0) {
        char buf[8192];
        int n = recibirParte(p.control, buf, sizeof buf);
        if (n == 0) {
          caer("el servidor cerró la conexión");
          return;
        }
        if (n < 0 && !enProgreso()) {
          caer("se cortó con el servidor");
          return;
        }
        if (n > 0) {
          p.entrada.append(buf, (size_t)n);
          ultimoRecibido = ahoraMs();
        }
      }

      // Marcos del servidor.
      size_t usado = 0;
      Tipo tipo;
      unsigned int canal = 0;
      std::string datos;
      while (true) {
        puente::Marco m = puente::leerMarco(p.entrada, usado, tipo, canal, datos);
        if (m == puente::Marco::Falta) break;
        if (m == puente::Marco::Roto) {
          {
            std::lock_guard<std::mutex> g(candado_);
            estado_ = "el servidor mandó algo que no se entiende";
          }
          avisar("puente: marco roto del servidor, se corta");
          return;
        }
        p.entrada.erase(0, usado);
        if (tipo == Tipo::Abrir) {
          Socket local = INVALIDO;
          std::string porque;
          if (!abrirConexion(hostLocal, puertoLocal, local, porque)) {
            p.salida += puente::armarMarco(Tipo::Falla, canal, porque);
            avisar("puente: no se pudo abrir el canal " + std::to_string(canal) + ": " + porque);
            continue;
          }
          PuentePrivado::Canal c;
          c.s = local;
          p.canales[canal] = c;
          p.salida += puente::armarMarco(Tipo::Abierto, canal, std::string());
          canales_ = (int)p.canales.size();
          avisar("puente: canal " + std::to_string(canal) + " abierto hacia " + cfg_.destino);
        } else if (tipo == Tipo::Datos) {
          auto it = p.canales.find(canal);
          if (it != p.canales.end() && it->second.s != INVALIDO)
            it->second.salida += datos;
        } else if (tipo == Tipo::Cerrar) {
          auto it = p.canales.find(canal);
          if (it != p.canales.end()) {
            cerrarSocket(it->second.s);
            p.canales.erase(it);
            canales_ = (int)p.canales.size();
            avisar("puente: canal " + std::to_string(canal) + " cerrado");
          }
        }
      }

      // Lo que llega de cada conexión local.
      for (auto& c : p.canales) {
        if (c.second.s == INVALIDO) continue;
        fd_set rc;
        FD_ZERO(&rc);
        FD_SET(c.second.s, &rc);
        timeval cero2{0, 0};
        if (select((int)c.second.s + 1, &rc, nullptr, nullptr, &cero2) <= 0) continue;
        char buf[MAX_DATOS];
        int n = recibirParte(c.second.s, buf, sizeof buf);
        if (n > 0) {
          p.salida += puente::armarMarco(Tipo::Datos, c.first, buf, (size_t)n);
        } else if (n == 0 || !enProgreso()) {
          p.salida += puente::armarMarco(Tipo::Cerrar, c.first, std::string());
          cerrarSocket(c.second.s);
          c.second.s = INVALIDO;
        }
      }
      // Limpia los canales que quedaron cerrados.
      for (auto it = p.canales.begin(); it != p.canales.end();) {
        if (it->second.s == INVALIDO) it = p.canales.erase(it);
        else ++it;
      }
      canales_ = (int)p.canales.size();
    }

    long long ahora = ahoraMs();
    if (ahora - ultimoLatido >= 20000) {
      p.salida += puente::armarMarco(Tipo::Latido, 0, std::string());
      ultimoLatido = ahora;
    }
    if (ahora - ultimoRecibido >= 60000) {
      caer("el servidor dejó de contestar");
      return;
    }
  }
}

}  // namespace olp

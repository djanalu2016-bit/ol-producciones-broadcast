#include <olp/emision.h>

#include <cstdio>
#include <cstring>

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

std::string base64(const std::string& entrada) {
  static const char* tabla = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  std::string salida;
  size_t i = 0;
  while (i + 2 < entrada.size()) {
    const unsigned v = (static_cast<unsigned char>(entrada[i]) << 16) |
                       (static_cast<unsigned char>(entrada[i + 1]) << 8) |
                       static_cast<unsigned char>(entrada[i + 2]);
    salida += tabla[(v >> 18) & 63];
    salida += tabla[(v >> 12) & 63];
    salida += tabla[(v >> 6) & 63];
    salida += tabla[v & 63];
    i += 3;
  }
  if (i + 1 == entrada.size()) {
    const unsigned v = static_cast<unsigned char>(entrada[i]) << 16;
    salida += tabla[(v >> 18) & 63];
    salida += tabla[(v >> 12) & 63];
    salida += "==";
  } else if (i + 2 == entrada.size()) {
    const unsigned v = (static_cast<unsigned char>(entrada[i]) << 16) |
                       (static_cast<unsigned char>(entrada[i + 1]) << 8);
    salida += tabla[(v >> 18) & 63];
    salida += tabla[(v >> 12) & 63];
    salida += tabla[(v >> 6) & 63];
    salida += '=';
  }
  return salida;
}

// Un encabezado HTTP no puede llevar saltos de línea adentro: se reemplazan por espacios.
std::string limpio(const std::string& s) {
  std::string r;
  for (char c : s) r += (c == '\r' || c == '\n') ? ' ' : c;
  return r;
}

}  // namespace

std::string pedidoDeEmision(const EmisionCfg& cfg) {
  std::string pedido;
  if (cfg.protocolo == ProtocoloEmision::Icecast2) {
    pedido += "PUT " + (cfg.puntoDeMontaje.empty() ? std::string("/stream") : cfg.puntoDeMontaje) +
              " HTTP/1.1\r\n";
    pedido += "Host: " + cfg.servidor + ":" + std::to_string(cfg.puerto) + "\r\n";
    pedido += "Authorization: Basic " + base64(cfg.usuario + ":" + cfg.clave) + "\r\n";
    pedido += "User-Agent: " + limpio(cfg.userAgent) + "\r\n";
    pedido += "Content-Type: " + limpio(cfg.tipoDeAudio) + "\r\n";
    if (!cfg.nombre.empty()) pedido += "ice-name: " + limpio(cfg.nombre) + "\r\n";
    if (!cfg.genero.empty()) pedido += "ice-genre: " + limpio(cfg.genero) + "\r\n";
    if (!cfg.descripcion.empty()) pedido += "ice-description: " + limpio(cfg.descripcion) + "\r\n";
    pedido += "ice-public: " + std::string(cfg.publico ? "1" : "0") + "\r\n";
    pedido += "ice-bitrate: " + std::to_string(cfg.bitrateKbps) + "\r\n";
    pedido += "Expect: 100-continue\r\n";
    pedido += "\r\n";
    return pedido;
  }
  // Shoutcast 1: el método es SOURCE, la clave va en el pedido y los datos van después de una
  // línea en blanco. El punto de montaje no existe; el servidor siempre usa el mismo.
  pedido += "SOURCE / HTTP/1.0\r\n";
  pedido += "Authorization: Basic " + base64(cfg.usuario + ":" + cfg.clave) + "\r\n";
  pedido += "User-Agent: " + limpio(cfg.userAgent) + "\r\n";
  pedido += "Content-Type: " + limpio(cfg.tipoDeAudio) + "\r\n";
  if (!cfg.nombre.empty()) pedido += "icy-name: " + limpio(cfg.nombre) + "\r\n";
  if (!cfg.genero.empty()) pedido += "icy-genre: " + limpio(cfg.genero) + "\r\n";
  if (!cfg.descripcion.empty()) pedido += "icy-description: " + limpio(cfg.descripcion) + "\r\n";
  pedido += "icy-pub: " + std::string(cfg.publico ? "1" : "0") + "\r\n";
  pedido += "icy-br: " + std::to_string(cfg.bitrateKbps) + "\r\n";
  pedido += "\r\n";
  return pedido;
}

std::string bloqueDeMetadata(const std::string& titulo) {
  if (titulo.empty()) return std::string();
  const std::string texto = "StreamTitle='" + limpio(titulo) + "';";
  const int bloques = static_cast<int>((texto.size() + 15) / 16);
  std::string salida;
  salida += static_cast<char>(bloques);
  salida += texto;
  salida.append(static_cast<size_t>(bloques) * 16 - texto.size(), '\0');
  return salida;
}

RespuestaEmision leerRespuesta(const std::string& cabeceras) {
  const size_t fin = cabeceras.find("\r\n");
  if (fin == std::string::npos) return RespuestaEmision::Incompleta;
  const std::string linea = cabeceras.substr(0, fin);
  if (linea.size() < 12 || linea.compare(0, 5, "HTTP/") != 0) return RespuestaEmision::Incompleta;
  const size_t espacio = linea.find(' ');
  if (espacio == std::string::npos || espacio + 4 > linea.size()) return RespuestaEmision::Incompleta;
  int codigo = 0;
  for (size_t i = espacio + 1; i < espacio + 4; i++) {
    if (linea[i] < '0' || linea[i] > '9') return RespuestaEmision::Incompleta;
    codigo = codigo * 10 + (linea[i] - '0');
  }
  if (codigo == 100 || codigo == 200 || codigo == 201 || codigo == 204)
    return RespuestaEmision::Aceptada;
  if (codigo == 401 || codigo == 403) return RespuestaEmision::ClaveRechazada;
  if (codigo == 404) return RespuestaEmision::NoEncontrado;
  if (codigo == 409) return RespuestaEmision::MontajeOcupado;
  return RespuestaEmision::Error;
}

std::string textoDeRespuesta(RespuestaEmision r) {
  switch (r) {
    case RespuestaEmision::Aceptada: return "el servidor aceptó la emisión";
    case RespuestaEmision::ClaveRechazada: return "el servidor rechazó el usuario o la clave";
    case RespuestaEmision::NoEncontrado: return "el servidor no encontró el punto de montaje";
    case RespuestaEmision::MontajeOcupado: return "el punto de montaje ya está ocupado";
    case RespuestaEmision::Error: return "el servidor contestó con un error";
    case RespuestaEmision::Incompleta: return "la respuesta del servidor llegó incompleta";
  }
  return "respuesta desconocida";
}

void Emision::conectar() {
  estado = EstadoEmision::Conectando;
  motivo.clear();
}

void Emision::aceptada() {
  estado = EstadoEmision::Emitiendo;
  intentos = 0;
  motivo.clear();
}

void Emision::rechazada(RespuestaEmision r) {
  estado = EstadoEmision::Fallada;
  motivo = textoDeRespuesta(r);
}

void Emision::seCorto(const std::string& porQue) {
  estado = EstadoEmision::Cortada;
  motivo = porQue;
  intentos++;
}

int Emision::esperaAntesDeReintentar() const {
  switch (intentos) {
    case 0: return 0;
    case 1: return 1;
    case 2: return 2;
    case 3: return 4;
    case 4: return 8;
    default: return 15;
  }
}

bool Emision::debeReintentar() const { return estado == EstadoEmision::Cortada; }

// --- Conexión real ---

ConexionEmision::~ConexionEmision() { cerrar(); }

bool ConexionEmision::abrir(const EmisionCfg& cfg, std::string& error) {
  cerrar();
#ifdef _WIN32
  static bool winsockListo = false;
  if (!winsockListo) {
    WSADATA d;
    if (WSAStartup(MAKEWORD(2, 2), &d) != 0) { error = "no se pudo iniciar la red en Windows"; return false; }
    winsockListo = true;
  }
#endif
  addrinfo pistas;
  std::memset(&pistas, 0, sizeof pistas);
  pistas.ai_family = AF_INET;
  pistas.ai_socktype = SOCK_STREAM;
  addrinfo* destino = nullptr;
  const std::string puerto = std::to_string(cfg.puerto);
  if (getaddrinfo(cfg.servidor.c_str(), puerto.c_str(), &pistas, &destino) != 0 || destino == nullptr) {
    error = "no se encontró el servidor «" + cfg.servidor + "»";
    return false;
  }
  long s = (long)socket(destino->ai_family, destino->ai_socktype, destino->ai_protocol);
  if (s < 0) { freeaddrinfo(destino); error = "no se pudo crear la conexión"; return false; }
  int uno = 1;
  setsockopt((int)s, IPPROTO_TCP, TCP_NODELAY, (const char*)&uno, sizeof uno);
  if (connect((int)s, destino->ai_addr, (int)destino->ai_addrlen) != 0) {
    freeaddrinfo(destino);
#ifdef _WIN32
    closesocket((SOCKET)s);
#else
    close((int)s);
#endif
    error = "no se pudo conectar con " + cfg.servidor + ":" + puerto;
    return false;
  }
  freeaddrinfo(destino);

  const std::string pedido = pedidoDeEmision(cfg);
  if (send((int)s, pedido.data(), (int)pedido.size(), 0) != (int)pedido.size()) {
    error = "no se pudo mandar el pedido de emisión";
#ifdef _WIN32
    closesocket((SOCKET)s);
#else
    close((int)s);
#endif
    return false;
  }

  std::string cabeceras;
  char buf[1024];
  while (cabeceras.find("\r\n\r\n") == std::string::npos && cabeceras.size() < 65536) {
    int n = recv((int)s, buf, (int)sizeof buf, 0);
    if (n <= 0) break;
    cabeceras.append(buf, (size_t)n);
  }
  const RespuestaEmision r = leerRespuesta(cabeceras);
  if (r != RespuestaEmision::Aceptada) {
    error = textoDeRespuesta(r);
#ifdef _WIN32
    closesocket((SOCKET)s);
#else
    close((int)s);
#endif
    return false;
  }
  socket_ = s;
  enviados_ = 0;
  return true;
}

bool ConexionEmision::enviar(const unsigned char* datos, int cuantos) {
  if (socket_ < 0 || datos == nullptr || cuantos <= 0) return false;
  int enviado = 0;
  while (enviado < cuantos) {
    int n = send((int)socket_, (const char*)datos + enviado, cuantos - enviado, 0);
    if (n <= 0) { cerrar(); return false; }
    enviado += n;
  }
  enviados_ += enviado;
  return true;
}

void ConexionEmision::cerrar() {
  if (socket_ < 0) return;
#ifdef _WIN32
  closesocket((SOCKET)socket_);
#else
  close((int)socket_);
#endif
  socket_ = -1;
}

}  // namespace olp

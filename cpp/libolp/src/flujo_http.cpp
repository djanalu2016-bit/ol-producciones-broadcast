#include <olp/flujo_http.h>

#ifdef _WIN32
#include <windows.h>
#include <wininet.h>
#include <algorithm>

namespace olp {

FlujoHttp::~FlujoHttp() { cerrar(); }

void FlujoHttp::cerrar()
{
  if (pedido_) { InternetCloseHandle((HINTERNET)pedido_); pedido_ = nullptr; }
  if (internet_) { InternetCloseHandle((HINTERNET)internet_); internet_ = nullptr; }
  abierto_ = false;
}

bool FlujoHttp::abrir(const std::string& url, int timeoutMs, std::string& error)
{
  cerrar();
  if (url.size() < 8 || (url.compare(0, 7, "http://") != 0 && url.compare(0, 8, "https://") != 0)) {
    error = "la dirección tiene que empezar con http o https";
    return false;
  }
  const std::wstring wurl(url.begin(), url.end());
  HINTERNET inet = InternetOpenW(L"OlProduccionesBroadcast/1.0", INTERNET_OPEN_TYPE_PRECONFIG,
                                 nullptr, nullptr, 0);
  if (!inet) { error = "no se pudo iniciar la conexión con internet"; return false; }
  InternetSetOptionW(inet, INTERNET_OPTION_CONNECT_TIMEOUT, &timeoutMs, sizeof timeoutMs);
  InternetSetOptionW(inet, INTERNET_OPTION_RECEIVE_TIMEOUT, &timeoutMs, sizeof timeoutMs);
  // Las emisoras mandan "ICY 200 OK" en vez de "HTTP/1.0 200"; sin esta marca, WinINet no lo acepta.
  HINTERNET ped = InternetOpenUrlW(inet, wurl.c_str(), nullptr, 0,
                                   INTERNET_FLAG_RELOAD | INTERNET_FLAG_NO_CACHE_WRITE |
                                   INTERNET_FLAG_PRAGMA_NOCACHE | INTERNET_FLAG_NO_UI, 0);
  if (!ped) {
    const DWORD e = GetLastError();
    InternetCloseHandle(inet);
    error = "no se pudo abrir la emisora (error " + std::to_string((unsigned long)e) + ")";
    return false;
  }
  internet_ = inet; pedido_ = ped; abierto_ = true;
  return true;
}

bool FlujoHttp::leer(std::vector<unsigned char>& datos)
{
  datos.clear();
  if (!abierto_ || !pedido_) return false;
  unsigned char buf[16384];
  DWORD n = 0;
  if (!InternetReadFile((HINTERNET)pedido_, buf, sizeof buf, &n)) { cerrar(); return false; }
  if (n == 0) { cerrar(); return false; }  // la emisora cerró
  datos.assign(buf, buf + n);
  return true;
}

}  // namespace olp

#else
// Linux: HTTP sin cifrar, para poder probar el lector acá. Con https no se puede todavía.
#include <cstring>
#include <netdb.h>
#include <sys/socket.h>
#include <unistd.h>

namespace olp {
namespace {
bool partirUrl(const std::string& url, std::string& host, std::string& puerto, std::string& ruta)
{
  if (url.compare(0, 7, "http://") != 0) return false;
  const size_t barra = url.find('/', 7);
  const std::string autoridad = url.substr(7, barra == std::string::npos ? std::string::npos : barra - 7);
  ruta = barra == std::string::npos ? "/" : url.substr(barra);
  const size_t dos = autoridad.find(':');
  host = autoridad.substr(0, dos);
  puerto = dos == std::string::npos ? "80" : autoridad.substr(dos + 1);
  return !host.empty();
}
}  // namespace

FlujoHttp::~FlujoHttp() { cerrar(); }

void FlujoHttp::cerrar()
{
  if (socket_ >= 0) { ::close(socket_); socket_ = -1; }
  resto_.clear();
  abierto_ = false;
}

bool FlujoHttp::abrir(const std::string& url, int timeoutMs, std::string& error)
{
  cerrar();
  std::string host, puerto, ruta;
  if (!partirUrl(url, host, puerto, ruta)) { error = "la dirección tiene que empezar con http"; return false; }
  addrinfo pistas{}, *res = nullptr;
  pistas.ai_socktype = SOCK_STREAM;
  if (getaddrinfo(host.c_str(), puerto.c_str(), &pistas, &res) != 0 || !res) {
    error = "no se encontró la emisora " + host;
    return false;
  }
  int s = ::socket(res->ai_family, res->ai_socktype, res->ai_protocol);
  if (s < 0) { freeaddrinfo(res); error = "no se pudo abrir la conexión"; return false; }
  timeval tv{}; tv.tv_sec = timeoutMs / 1000; tv.tv_usec = (timeoutMs % 1000) * 1000;
  setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
  if (::connect(s, res->ai_addr, res->ai_addrlen) != 0) {
    freeaddrinfo(res); ::close(s);
    error = "no se pudo conectar con la emisora";
    return false;
  }
  freeaddrinfo(res);
  const std::string pedido = "GET " + ruta + " HTTP/1.0\r\nHost: " + host +
                             "\r\nUser-Agent: OlProduccionesBroadcast/1.0\r\nIcy-MetaData: 1\r\n\r\n";
  if (::send(s, pedido.data(), pedido.size(), 0) < 0) {
    ::close(s); error = "no se pudo pedir el audio a la emisora"; return false;
  }
  socket_ = s; abierto_ = true;
  return true;
}

bool FlujoHttp::leer(std::vector<unsigned char>& datos)
{
  datos.clear();
  if (!abierto_ || socket_ < 0) return false;
  unsigned char buf[16384];
  const ssize_t n = ::recv(socket_, buf, sizeof buf, 0);
  if (n <= 0) { cerrar(); return false; }
  datos.assign(buf, buf + n);
  return true;
}

}  // namespace olp
#endif

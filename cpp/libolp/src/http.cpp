#include <olp/http.h>
#ifdef _WIN32
#include <windows.h>
#include <wininet.h>
namespace olp {
std::string httpGetConCabecera(const std::wstring& url, const std::wstring& cabecera, int timeoutMs) {
  std::string r;
  HINTERNET h = InternetOpenW(L"OlProducciones/1.0", INTERNET_OPEN_TYPE_PRECONFIG, nullptr, nullptr, 0);
  if (!h) return r;
  InternetSetOptionW(h, INTERNET_OPTION_CONNECT_TIMEOUT, &timeoutMs, sizeof timeoutMs);
  InternetSetOptionW(h, INTERNET_OPTION_SEND_TIMEOUT, &timeoutMs, sizeof timeoutMs);
  InternetSetOptionW(h, INTERNET_OPTION_RECEIVE_TIMEOUT, &timeoutMs, sizeof timeoutMs);
  const DWORD largo = (DWORD)(cabecera.size() * sizeof(wchar_t));
  HINTERNET u = InternetOpenUrlW(h, url.c_str(), cabecera.empty() ? nullptr : cabecera.c_str(), largo,
                                 INTERNET_FLAG_RELOAD | INTERNET_FLAG_NO_CACHE_WRITE | INTERNET_FLAG_PRAGMA_NOCACHE, 0);
  if (u) {
    char buf[16384]; DWORD n = 0;
    while (InternetReadFile(u, buf, sizeof buf, &n) && n) r.append(buf, n);
    InternetCloseHandle(u);
  }
  InternetCloseHandle(h);
  return r;
}

std::string httpGet(const std::wstring& url, int timeoutMs) {
  return httpGetConCabecera(url, std::wstring(), timeoutMs);
}
}


#else
// Linux: HTTP mínimo sobre sockets. HTTPS todavía no: devuelve vacío hasta integrar una biblioteca TLS.
#include <olp/http.h>
#include <cstring>
#include <string>
#include <netdb.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
namespace olp {
static std::string a8(const std::wstring& w) {
  std::string s;
  for (wchar_t c : w) {
    unsigned int u = (unsigned int)c;
    if (u < 0x80) s += (char)u;
    else if (u < 0x800) { s += (char)(0xC0 | (u >> 6)); s += (char)(0x80 | (u & 0x3F)); }
    else if (u < 0x10000) { s += (char)(0xE0 | (u >> 12)); s += (char)(0x80 | ((u >> 6) & 0x3F)); s += (char)(0x80 | (u & 0x3F)); }
    else { s += (char)(0xF0 | (u >> 18)); s += (char)(0x80 | ((u >> 12) & 0x3F)); s += (char)(0x80 | ((u >> 6) & 0x3F)); s += (char)(0x80 | (u & 0x3F)); }
  }
  return s;
}
std::string httpGet(const std::wstring& urlW, int timeoutMs) {
  std::string url = a8(urlW);
  if (url.compare(0, 7, "http://") != 0) return std::string();  // https:// pendiente (necesita TLS)
  std::string resto = url.substr(7), host, puerto = "80", ruta = "/";
  size_t barra = resto.find('/');
  std::string autoridad = barra == std::string::npos ? resto : resto.substr(0, barra);
  if (barra != std::string::npos) ruta = resto.substr(barra);
  size_t dos = autoridad.find(':');
  host = dos == std::string::npos ? autoridad : autoridad.substr(0, dos);
  if (dos != std::string::npos) puerto = autoridad.substr(dos + 1);
  addrinfo pistas = {}, *res = nullptr;
  pistas.ai_family = AF_UNSPEC; pistas.ai_socktype = SOCK_STREAM;
  if (getaddrinfo(host.c_str(), puerto.c_str(), &pistas, &res) != 0 || !res) return std::string();
  int fd = socket(res->ai_family, res->ai_socktype, res->ai_protocol);
  std::string salida;
  if (fd >= 0) {
    timeval tv = {timeoutMs / 1000, (timeoutMs % 1000) * 1000};
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
    setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv);
    if (connect(fd, res->ai_addr, res->ai_addrlen) == 0) {
      std::string pedido = "GET " + ruta + " HTTP/1.0\r\nHost: " + host + "\r\nUser-Agent: OlProducciones/1.0\r\nConnection: close\r\n\r\n";
      if (send(fd, pedido.data(), pedido.size(), 0) > 0) {
        char buf[16384]; ssize_t n;
        while ((n = recv(fd, buf, sizeof buf, 0)) > 0) salida.append(buf, (size_t)n);
      }
      size_t fin = salida.find("\r\n\r\n");
      if (fin != std::string::npos) {
        std::string cabecera = salida.substr(0, fin);
        salida = salida.substr(fin + 4);
        if (cabecera.find("Transfer-Encoding: chunked") != std::string::npos) {
          std::string limpio; size_t i = 0;
          while (i < salida.size()) {
            size_t f = salida.find("\r\n", i); if (f == std::string::npos) break;
            long largo = strtol(salida.substr(i, f - i).c_str(), nullptr, 16);
            if (largo <= 0) break;
            limpio.append(salida, f + 2, (size_t)largo); i = f + 2 + (size_t)largo + 2;
          }
          salida = limpio;
        }
      } else salida.clear();
    }
    close(fd);
  }
  freeaddrinfo(res);
  return salida;
}
}
#endif

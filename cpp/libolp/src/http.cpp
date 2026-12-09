#include <olp/http.h>
#ifdef _WIN32
#include <windows.h>
#include <wininet.h>
namespace olp {
std::string httpGet(const std::wstring& url, int timeoutMs) {
  std::string r;
  HINTERNET h = InternetOpenW(L"OlProducciones/1.0", INTERNET_OPEN_TYPE_PRECONFIG, nullptr, nullptr, 0);
  if (!h) return r;
  InternetSetOptionW(h, INTERNET_OPTION_CONNECT_TIMEOUT, &timeoutMs, sizeof timeoutMs);
  InternetSetOptionW(h, INTERNET_OPTION_SEND_TIMEOUT, &timeoutMs, sizeof timeoutMs);
  InternetSetOptionW(h, INTERNET_OPTION_RECEIVE_TIMEOUT, &timeoutMs, sizeof timeoutMs);
  HINTERNET u = InternetOpenUrlW(h, url.c_str(), nullptr, 0, INTERNET_FLAG_RELOAD | INTERNET_FLAG_NO_CACHE_WRITE | INTERNET_FLAG_PRAGMA_NOCACHE, 0);
  if (u) {
    char buf[16384]; DWORD n = 0;
    while (InternetReadFile(u, buf, sizeof buf, &n) && n) r.append(buf, n);
    InternetCloseHandle(u);
  }
  InternetCloseHandle(h);
  return r;
}
}
#endif

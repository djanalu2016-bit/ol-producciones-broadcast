#include <olp/updater.h>
#include <olp/json.h>
#include <cstdlib>
namespace olp {
Manifest parseManifest(const std::string& t) {
  Manifest m; bool ok = false; Json j = Json::parse(t, &ok);
  if (!ok || j.type != Json::Object) return m;
  m.version = j.at("versionName").str(); m.url = j.at("installer_url").str(); m.sha256 = j.at("sha256").str(); m.notas = j.at("notas").str();
  m.ok = !m.version.empty() && !m.url.empty() && m.sha256.size() == 64;
  return m;
}
static int part(const std::string& s, size_t& i) { int v = 0; while (i < s.size() && s[i] >= '0' && s[i] <= '9') v = v * 10 + (s[i++] - '0'); if (i < s.size() && s[i] == '.') i++; return v; }
int compareVersions(const std::string& a, const std::string& b) {
  size_t i = 0, k = 0;
  while (i < a.size() || k < b.size()) { int x = part(a, i), y = part(b, k); if (x != y) return x < y ? -1 : 1; }
  return 0;
}
}

#ifdef _WIN32
#include <olp/http.h>
#include <olp/sha256.h>
#include <windows.h>
#include <shellapi.h>
namespace olp { std::wstring widen(const std::string&); }
namespace olp {
struct ActArgs { HWND hwnd; std::wstring json; std::string instalada; };
static DWORD WINAPI hiloAct(LPVOID p) {
  ActArgs* a = (ActArgs*)p;
  Manifest m = parseManifest(httpGet(a->json + L"?t=" + std::to_wstring(GetTickCount64()), 15000));
  if (hayActualizacion(a->instalada, m) && !m.url.empty() && !m.sha256.empty()) {
    std::string bin = httpGet(widen(m.url), 60000);
    if (!bin.empty() && sha256hex(bin) == m.sha256) {
      wchar_t tmp[MAX_PATH]; GetTempPathW(MAX_PATH, tmp);
      std::wstring ruta = std::wstring(tmp) + L"Instalar-Ol-Producciones-" + widen(m.version) + L".exe";
      HANDLE hf = CreateFileW(ruta.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
      bool bien = false;
      if (hf != INVALID_HANDLE_VALUE) { DWORD esc = 0; bien = WriteFile(hf, bin.data(), (DWORD)bin.size(), &esc, nullptr) && esc == bin.size(); CloseHandle(hf); }
      if (bien) {
        ShellExecuteW(nullptr, L"open", ruta.c_str(), L"/actualizar", nullptr, SW_SHOWNORMAL);
        PostMessageW(a->hwnd, WM_CLOSE, 0, 0);
      }
    }
  }
  delete a; return 0;
}
void autoActualizarSilencioso(void* hwnd, const std::wstring& jsonUrl, const std::string& instalada) {
  ActArgs* a = new ActArgs{ (HWND)hwnd, jsonUrl, instalada };
  HANDLE t = CreateThread(nullptr, 0, hiloAct, a, 0, nullptr);
  if (t) CloseHandle(t); else delete a;
}
}
#endif

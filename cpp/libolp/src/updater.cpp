#include <olp/updater.h>
#include <olp/json.h>
#include <cstdlib>
#include <ctime>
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
#include <olp/registro.h>
#include <olp/sha256.h>
#include <windows.h>
#include <shellapi.h>
#include <shlobj.h>
namespace olp { std::wstring widen(const std::string&); }
namespace olp {
struct ActArgs { HWND hwnd; std::wstring json; std::string instalada; };
// Marca del último instalador que se lanzó: si el mismo se vuelve a encontrar en el canal, no se
// lanza otra vez hasta que pase un día. Así una versión mal puesta no deja el programa cerrándose
// solo en cada arranque.
static std::wstring archivoMarca() {
  wchar_t base[MAX_PATH];
  if (SHGetFolderPathW(nullptr, CSIDL_APPDATA, nullptr, 0, base) != S_OK) return L"";
  std::wstring d = std::wstring(base) + L"\\Ol Producciones Broadcast";
  CreateDirectoryW(d.c_str(), nullptr);
  return d + L"\\ultima-actualizacion.txt";
}

static bool yaSeIntento(const std::string& sha) {
  const std::wstring ruta = archivoMarca();
  if (ruta.empty() || sha.empty()) return false;
  HANDLE h = CreateFileW(ruta.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                         FILE_ATTRIBUTE_NORMAL, nullptr);
  if (h == INVALID_HANDLE_VALUE) return false;
  char buffer[256] = {0};
  DWORD leidos = 0;
  ReadFile(h, buffer, sizeof(buffer) - 1, &leidos, nullptr);
  CloseHandle(h);
  std::string contenido(buffer, leidos);
  const size_t corte = contenido.find('\n');
  const std::string guardada = corte == std::string::npos ? contenido : contenido.substr(0, corte);
  if (guardada != sha) return false;
  // El mismo instalador no se vuelve a lanzar hasta que pase un día: si falló, se puede reintentar
  // mañana, pero no en cada arranque.
  long long cuando = 0;
  if (corte != std::string::npos) {
    try { cuando = std::stoll(contenido.substr(corte + 1)); } catch (...) { cuando = 0; }
  }
  const long long ahora = (long long)time(nullptr);
  return cuando > 0 && ahora - cuando < 24 * 3600;
}

static void anotarIntento(const std::string& sha) {
  const std::wstring ruta = archivoMarca();
  if (ruta.empty()) return;
  HANDLE h = CreateFileW(ruta.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                         FILE_ATTRIBUTE_NORMAL, nullptr);
  if (h == INVALID_HANDLE_VALUE) return;
  std::string contenido = sha + "\n" + std::to_string((long long)time(nullptr)) + "\n";
  DWORD escritos = 0;
  WriteFile(h, contenido.data(), (DWORD)contenido.size(), &escritos, nullptr);
  CloseHandle(h);
}

// El archivo del canal se sirve por un caché que puede tardar unos minutos en mostrar lo último.
// Por eso, si lo que llegó no es más nuevo que lo instalado, se pregunta también a la API de
// GitHub, que no pasa por ese caché, y se usa lo que diga.
static Manifest leerCanal(const std::wstring& url, const std::string& instalada) {
  Manifest m = parseManifest(httpGet(url + L"?t=" + std::to_wstring(GetTickCount64()), 15000));
  if (hayActualizacion(instalada, m)) return m;
  std::wstring api = url;
  const std::wstring crudo = L"https://raw.githubusercontent.com/";
  const std::wstring conApi = L"https://api.github.com/repos/";
  if (api.compare(0, crudo.size(), crudo) == 0) {
    std::wstring resto = api.substr(crudo.size());          // usuario/repo/rama/archivo
    size_t barra1 = resto.find(L'/');
    size_t barra2 = barra1 == std::wstring::npos ? std::wstring::npos : resto.find(L'/', barra1 + 1);
    size_t barra3 = barra2 == std::wstring::npos ? std::wstring::npos : resto.find(L'/', barra2 + 1);
    if (barra3 != std::wstring::npos) {
      std::wstring repo = resto.substr(0, barra2);           // usuario/repo
      std::wstring archivo = resto.substr(barra3 + 1);
      std::wstring apiUrl = conApi + repo + L"/contents/" + archivo;
      Manifest m2 = parseManifest(httpGetConCabecera(
          apiUrl + L"?t=" + std::to_wstring(GetTickCount64()),
          L"Accept: application/vnd.github.raw", 15000));
      if (m2.ok && (!m.ok || compareVersions(m2.version, m.version) > 0)) {
        anotar("actualización: la API del canal dice " + m2.version + " y el archivo decía " + m.version);
        return m2;
      }
    }
  }
  return m;
}

static DWORD WINAPI hiloAct(LPVOID p) {
  ActArgs* a = (ActArgs*)p;
  pasoActual("actualización: leyendo el canal");
  Manifest m = leerCanal(a->json, a->instalada);
  if (!m.ok) {
    anotar("actualización: el canal no respondió o no se pudo leer");
  } else if (!hayActualizacion(a->instalada, m)) {
    anotar("actualización: no hay nada nuevo, el canal dice " + m.version);
  } else if (yaSeIntento(m.sha256)) {
    anotar("actualización: ya se intentó este mismo instalador, no se repite");
  } else if (hayActualizacion(a->instalada, m) && !m.url.empty() && !m.sha256.empty()) {
    anotar("actualización: el canal ofrece " + m.version + ", se descarga");
    std::string bin = httpGet(widen(m.url), 60000);
    if (bin.empty()) anotar("actualización: no se pudo descargar el instalador");
    else if (sha256hex(bin) != m.sha256) anotar("actualización: el instalador no coincide con la huella del canal");
    if (!bin.empty() && sha256hex(bin) == m.sha256) {
      wchar_t tmp[MAX_PATH]; GetTempPathW(MAX_PATH, tmp);
      std::wstring ruta = std::wstring(tmp) + L"Instalar-Ol-Producciones-" + widen(m.version) + L".exe";
      HANDLE hf = CreateFileW(ruta.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
      bool bien = false;
      if (hf != INVALID_HANDLE_VALUE) { DWORD esc = 0; bien = WriteFile(hf, bin.data(), (DWORD)bin.size(), &esc, nullptr) && esc == bin.size(); CloseHandle(hf); }
      if (bien) {
        anotarIntento(m.sha256);
        anotar("actualización: se lanza el instalador y se cierra esta ventana");
        ShellExecuteW(nullptr, L"open", ruta.c_str(), L"/actualizar", nullptr, SW_SHOWNORMAL);
        PostMessageW(a->hwnd, WM_CLOSE, 0, 0);
      } else {
        anotar("actualización: no se pudo escribir el instalador en la carpeta temporal");
      }
    }
  }
  delete a; return 0;
}
bool consultarCanal(const std::wstring& jsonUrl, const std::string& instalada,
                    std::string& version, std::string& error) {
  version.clear();
  error.clear();
  Manifest m = leerCanal(jsonUrl, instalada);
  if (!m.ok) { error = "el canal no respondio o no se pudo leer"; return false; }
  if (hayActualizacion(instalada, m)) version = m.version;
  return true;
}

void autoActualizarSilencioso(void* hwnd, const std::wstring& jsonUrl, const std::string& instalada) {
  ActArgs* a = new ActArgs{ (HWND)hwnd, jsonUrl, instalada };
  HANDLE t = CreateThread(nullptr, 0, hiloAct, a, 0, nullptr);
  if (t) CloseHandle(t); else delete a;
}
}
#endif

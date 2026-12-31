#include <olp/config.h>
#include <fstream>
#include <sstream>
#include <cstdlib>
#ifdef _WIN32
#include <windows.h>
#include <dpapi.h>
#include <shlobj.h>
#else
#include <unistd.h>
#include <sys/stat.h>
#endif
namespace olp {
#ifdef _WIN32
static std::string toUtf8(const std::wstring& w) { if (w.empty()) return ""; int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), nullptr, 0, nullptr, nullptr); std::string s(n, 0); WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), &s[0], n, nullptr, nullptr); return s; }
std::wstring widen(const std::string& s) { if (s.empty()) return L""; int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0); std::wstring w(n, 0); MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), &w[0], n); return w; }
std::string Config::dir() { wchar_t b[MAX_PATH]; if (SHGetFolderPathW(nullptr, CSIDL_APPDATA, nullptr, 0, b) != S_OK) return "."; return toUtf8(b) + "\\Ol Producciones Broadcast"; }
// El programa guarda en ajustes-cpp.json: el mismo archivo que lee. Antes leía ajustes.json y
// guardaba en ajustes-cpp.json, así que cada arranque empezaba de cero y se perdía lo cargado.
std::string Config::path() { return dir() + "\\ajustes-cpp.json"; }
#else
std::wstring widen(const std::string& s) { std::wstring w; for (unsigned char c : s) w += (wchar_t)c; return w; }
// Linux: la misma carpeta, en el sitio que corresponde ($XDG_CONFIG_HOME u home/.config).
std::string Config::dir() {
  const char* x = getenv("XDG_CONFIG_HOME");
  std::string base = (x && *x) ? std::string(x) : (std::string(getenv("HOME") ? getenv("HOME") : ".") + "/.config");
  std::string d = base + "/Ol Producciones Broadcast";
  mkdir(d.c_str(), 0755);
  return d;
}
std::string Config::path() { return dir() + "/ajustes-cpp.json"; }
#endif
// El mapeo de los nombres de campo vive en config_json.cpp (igual que en el motor del panel).
// Contraseñas: en Windows se cifran con DPAPI del usuario; en Linux no hay cifrado del sistema
// todavía, así que no se guardan (se devuelve vacío y el programa las vuelve a pedir).
#ifdef _WIN32
namespace {
const char* kBase64 = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
std::string aBase64(const unsigned char* datos, std::size_t cuantos) {
  std::string sale;
  for (std::size_t i = 0; i < cuantos; i += 3) {
    const unsigned int a = datos[i];
    const unsigned int b = i + 1 < cuantos ? datos[i + 1] : 0;
    const unsigned int d = i + 2 < cuantos ? datos[i + 2] : 0;
    const unsigned int trio = (a << 16) | (b << 8) | d;
    sale += kBase64[(trio >> 18) & 63]; sale += kBase64[(trio >> 12) & 63];
    sale += i + 1 < cuantos ? kBase64[(trio >> 6) & 63] : '=';
    sale += i + 2 < cuantos ? kBase64[trio & 63] : '=';
  }
  return sale;
}
std::vector<unsigned char> deBase64(const std::string& texto) {
  std::vector<unsigned char> sale;
  int valor = 0, bits = -8;
  for (char ch : texto) {
    if (ch == '=') break;
    const char* pos = std::strchr(kBase64, ch);
    if (pos == nullptr) continue;
    valor = (valor << 6) + (int)(pos - kBase64);
    bits += 6;
    if (bits >= 0) { sale.push_back((unsigned char)((valor >> bits) & 0xFF)); bits -= 8; }
  }
  return sale;
}
}  // namespace
std::string Config::proteger(const std::string& texto) {
  if (texto.empty()) return "";
  DATA_BLOB entrada;
  entrada.pbData = (BYTE*)texto.data();
  entrada.cbData = (DWORD)texto.size();
  DATA_BLOB salida = {0, nullptr};
  if (!CryptProtectData(&entrada, nullptr, nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &salida)) return "";
  const std::string codificado = aBase64(salida.pbData, salida.cbData);
  LocalFree(salida.pbData);
  return codificado;
}
std::string Config::desproteger(const std::string& guardado) {
  if (guardado.empty()) return "";
  const std::vector<unsigned char> datos = deBase64(guardado);
  if (datos.empty()) return "";
  DATA_BLOB entrada;
  entrada.pbData = (BYTE*)datos.data();
  entrada.cbData = (DWORD)datos.size();
  DATA_BLOB salida = {0, nullptr};
  if (!CryptUnprotectData(&entrada, nullptr, nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &salida)) return "";
  const std::string claro((const char*)salida.pbData, salida.cbData);
  LocalFree(salida.pbData);
  return claro;
}
#else
std::string Config::proteger(const std::string& texto) { (void)texto; return ""; }
std::string Config::desproteger(const std::string& guardado) { (void)guardado; return ""; }
#endif

Config Config::load() { std::ifstream f(path(), std::ios::binary); if (!f) return Config(); std::stringstream ss; ss << f.rdbuf(); bool ok; Json j = Json::parse(ss.str(), &ok); if (!ok || j.type != Json::Object) return Config(); return fromJson(j); }
bool Config::save() const { return saveComo(path()); }

bool Config::saveComo(const std::string& ruta) const {
  dir();  // crea la carpeta si falta
  std::string tmp = ruta + ".nuevo";
  { std::ofstream f(tmp, std::ios::binary); if (!f) return false; f << toJson().dump(); }
#ifdef _WIN32
  return MoveFileExA(tmp.c_str(), ruta.c_str(), MOVEFILE_REPLACE_EXISTING) != 0;
#else
  return std::rename(tmp.c_str(), ruta.c_str()) == 0;
#endif
}
}

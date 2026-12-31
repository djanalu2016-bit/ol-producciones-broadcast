#include <olp/registro.h>

#include <cstdio>
#include <ctime>
#include <atomic>
#include <chrono>
#include <mutex>
#include <string>

#ifdef _WIN32
#include <windows.h>
#include <shlobj.h>
#else
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace olp {
namespace {
std::mutex candado;
std::atomic<const char*> paso{""};
std::atomic<const char*> pasoUi{""};
std::atomic<const char*> pasoAudioHilo{""};
std::atomic<unsigned long> ultimoLatidoMs{0};

unsigned long ahoraEnMs() {
  using namespace std::chrono;
  return (unsigned long)duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
}
FILE* archivo = nullptr;
std::string ruta;

std::string carpetaDeLaApp() {
#ifdef _WIN32
  wchar_t base[MAX_PATH];
  if (SHGetFolderPathW(nullptr, CSIDL_APPDATA, nullptr, 0, base) != S_OK) return ".";
  std::wstring d = std::wstring(base) + L"\\Ol Producciones Broadcast";
  CreateDirectoryW(d.c_str(), nullptr);
  std::string salida;
  int n = WideCharToMultiByte(CP_UTF8, 0, d.c_str(), -1, nullptr, 0, nullptr, nullptr);
  if (n > 1) {
    salida.resize((size_t)n - 1);
    WideCharToMultiByte(CP_UTF8, 0, d.c_str(), -1, &salida[0], n, nullptr, nullptr);
  }
  return salida;
#else
  const char* x = getenv("XDG_CONFIG_HOME");
  std::string base = (x && *x) ? std::string(x) : (std::string(getenv("HOME") ? getenv("HOME") : ".") + "/.config");
  std::string d = base + "/Ol Producciones Broadcast";
  mkdir(d.c_str(), 0755);
  return d;
#endif
}

void rotarSiCrecio() {
  if (!archivo || ruta.empty()) return;
  long largo = ftell(archivo);
  if (largo < 512 * 1024) return;
  fclose(archivo);
  archivo = nullptr;
  const std::string anterior = ruta + ".anterior";
  std::remove(anterior.c_str());
  std::rename(ruta.c_str(), anterior.c_str());
  archivo = fopen(ruta.c_str(), "ab");
  // El archivo nuevo lleva su encabezado: sin esto, después de rotar el registro arranca sin decir
  // cuándo ni cómo empezó, y eso fue justo lo que faltó la última vez.
  if (archivo) {
    std::time_t ahora = std::time(nullptr);
    std::tm local{};
#ifdef _WIN32
    localtime_s(&local, &ahora);
#else
    localtime_r(&ahora, &local);
#endif
    std::fprintf(archivo, "\n===== arranque %04d-%02d-%02d %02d:%02d:%02d (después de rotar) =====\n",
                 local.tm_year + 1900, local.tm_mon + 1, local.tm_mday, local.tm_hour, local.tm_min,
                 local.tm_sec);
    std::fflush(archivo);
  }
}
}  // namespace

void abrirRegistro() {
  std::lock_guard<std::mutex> g(candado);
  if (archivo) return;
  ruta = carpetaDeLaApp() + "/arranque-cpp.log";
  archivo = fopen(ruta.c_str(), "ab");
  if (archivo) {
    std::time_t ahora = std::time(nullptr);
    std::tm local{};
#ifdef _WIN32
    localtime_s(&local, &ahora);
#else
    localtime_r(&ahora, &local);
#endif
    std::fprintf(archivo, "\n===== arranque %04d-%02d-%02d %02d:%02d:%02d =====\n",
                 local.tm_year + 1900, local.tm_mon + 1, local.tm_mday, local.tm_hour, local.tm_min,
                 local.tm_sec);
    std::fflush(archivo);
  }
}

void anotar(const std::string& texto) {
  // Si la falla ocurre justo mientras este mismo hilo está escribiendo en el registro, volver a
  // entrar acá sería esperar un candado que ya tiene tomado: se saltea la línea y se sigue.
  thread_local bool dentro = false;
  if (dentro) return;
  dentro = true;
  struct Suelta { bool* b; ~Suelta() { *b = false; } } suelta{&dentro};
  std::lock_guard<std::mutex> g(candado);
  if (!archivo) return;
  std::time_t ahora = std::time(nullptr);
  std::tm local{};
#ifdef _WIN32
  localtime_s(&local, &ahora);
#else
  localtime_r(&ahora, &local);
#endif
  std::fprintf(archivo, "%02d:%02d:%02d  %s\n", local.tm_hour, local.tm_min, local.tm_sec,
               texto.c_str());
  std::fflush(archivo);   // se escribe al instante: si el programa se cae, queda
  rotarSiCrecio();
}

void anotar(const std::wstring& texto) {
#ifdef _WIN32
  if (texto.empty()) { anotar(std::string()); return; }
  int n = WideCharToMultiByte(CP_UTF8, 0, texto.c_str(), -1, nullptr, 0, nullptr, nullptr);
  if (n <= 1) { anotar(std::string()); return; }
  std::string utf8((size_t)n - 1, '\0');
  WideCharToMultiByte(CP_UTF8, 0, texto.c_str(), -1, &utf8[0], n, nullptr, nullptr);
  anotar(utf8);
#else
  anotar(std::string(texto.begin(), texto.end()));
#endif
}

void latir() { ultimoLatidoMs.store(ahoraEnMs()); }

unsigned long milisegundosSinLatido() {
  const unsigned long u = ultimoLatidoMs.load();
  return u ? ahoraEnMs() - u : 0;
}

void pasoActual(const char* texto) { paso.store(texto ? texto : ""); }
void pasoInterfaz(const char* texto) { pasoUi.store(texto ? texto : ""); paso.store(texto ? texto : ""); }
void pasoAudio(const char* texto) { pasoAudioHilo.store(texto ? texto : ""); paso.store(texto ? texto : ""); }

static const char* nombreDeLaFalla(unsigned long codigo) {
  switch (codigo) {
    case 0x80000003UL: return "trampa del compilador (breakpoint)";
    case 0xC0000005UL: return "acceso a memoria inválido";
    case 0xC00000FDUL: return "desborde de pila";
    case 0xC0000409UL: return "cierre por falla interna del sistema";
    case 0xC0000374UL: return "montículo dañado";
    default: return "desconocido";
  }
}

void anotarFallaSinPila(unsigned long codigo, const void* donde, const void* base) {
  unsigned long long desplazamiento = 0;
  if (base && donde) desplazamiento = (unsigned long long)((const char*)donde - (const char*)base);
  char linea[512];
  std::snprintf(linea, sizeof(linea), "falla: código 0x%08lx (%s), en el desplazamiento 0x%llx del programa",
                codigo, nombreDeLaFalla(codigo), desplazamiento);
  anotar(linea);
  char dondeEstaba[256];
  std::snprintf(dondeEstaba, sizeof(dondeEstaba), "  último paso: %s", paso.load());
  anotar(dondeEstaba);
  char porHilo[512];
  std::snprintf(porHilo, sizeof(porHilo), "  último paso de la interfaz: %s | del audio: %s",
                pasoUi.load(), pasoAudioHilo.load());
  anotar(porHilo);
}

void anotarPila(const void* const* pila, int cuantos, const void* base) {
  if (!pila || cuantos <= 0) return;
  char linea[512];
  for (int i = 0; i < cuantos; i++) {
    unsigned long long d = base ? (unsigned long long)((const char*)pila[i] - (const char*)base) : 0;
    std::snprintf(linea, sizeof(linea), "  pila %02d: 0x%p  (+0x%llx)", i, pila[i], d);
    anotar(linea);
  }
}

void anotarFalla(unsigned long codigo, const void* donde, const void* base,
                 const void* const* pila, int cuantos) {
  char linea[512];
  const char* nombre = "desconocido";
  switch (codigo) {
    case 0x80000003UL: nombre = "trampa del compilador (breakpoint)"; break;
    case 0xC0000005UL: nombre = "acceso a memoria inválido"; break;
    case 0xC00000FDUL: nombre = "desborde de pila"; break;
    case 0xC0000409UL: nombre = "cierre por falla interna del sistema"; break;
    case 0xC0000374UL: nombre = "montículo dañado"; break;
    default: break;
  }
  unsigned long long desplazamiento = 0;
  if (base && donde) desplazamiento = (unsigned long long)((const char*)donde - (const char*)base);
  std::snprintf(linea, sizeof(linea), "falla: código 0x%08lx (%s), en el desplazamiento 0x%llx del programa",
                codigo, nombre, desplazamiento);
  anotar(linea);
  {
    char dondeEstaba[256];
    std::snprintf(dondeEstaba, sizeof(dondeEstaba), "  último paso: %s", paso.load());
    anotar(dondeEstaba);
    {
      char porHilo[512];
      std::snprintf(porHilo, sizeof(porHilo), "  último paso de la interfaz: %s | del audio: %s",
                    pasoUi.load(), pasoAudioHilo.load());
      anotar(porHilo);
    }
  }
  if (pila && cuantos > 0) {
    for (int i = 0; i < cuantos; i++) {
      unsigned long long d = base ? (unsigned long long)((const char*)pila[i] - (const char*)base) : 0;
      std::snprintf(linea, sizeof(linea), "  pila %02d: 0x%p  (+0x%llx)", i, pila[i], d);
      anotar(linea);
    }
  }
}

std::string rutaDelRegistro() {
  std::lock_guard<std::mutex> g(candado);
  return ruta;
}

}  // namespace olp

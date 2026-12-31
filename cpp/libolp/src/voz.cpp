#include <olp/voz.h>
#include <olp/registro.h>
#include <string>
#include <mutex>
#ifdef _WIN32
namespace olp {
typedef int (WINAPI* OlNvTest)();
typedef int (WINAPI* OlNvSpeak)(const wchar_t*);
// Busca la biblioteca de NVDA. No alcanza con pedirla por nombre: NVDA no la deja en el PATH ni
// en la carpeta del programa, así que hay que ir a buscarla a su carpeta de instalación. Sin esto
// el programa no dice nada nunca y parece que no hace nada.
// Un solo turno para hablar: la interfaz, el puente y el audio pueden pedir voz al mismo tiempo, y
// la biblioteca de NVDA no aguanta dos llamadas a la vez (se queda muda o traba al que llama).
static std::mutex candadoVoz;

static HMODULE cargarClienteNvda() {
  static HMODULE guardado = nullptr;
  static bool buscado = false;
  if (buscado) return guardado;
  buscado = true;
  const wchar_t* nombres[] = {L"nvdaControllerClient64.dll", L"nvdaControllerClient.dll"};
  // 1. Donde NVDA dice que está instalado.
  wchar_t ruta[MAX_PATH] = L"";
  DWORD largo = sizeof ruta;
  HKEY k = nullptr;
  if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\App Paths\\nvda.exe", 0, KEY_READ, &k) == ERROR_SUCCESS) {
    if (RegQueryValueExW(k, nullptr, nullptr, nullptr, (LPBYTE)ruta, &largo) == ERROR_SUCCESS && ruta[0]) {
      std::wstring dir = ruta;
      size_t barra = dir.find_last_of(L"\\");
      if (barra != std::wstring::npos) {
        dir = dir.substr(0, barra);
        for (const wchar_t* n : nombres) {
          guardado = LoadLibraryW((dir + L"\\" + n).c_str());
          if (guardado) { RegCloseKey(k); return guardado; }
        }
      }
    }
    RegCloseKey(k);
  }
  // 2. Las carpetas de siempre.
  const wchar_t* carpetas[] = {L"ProgramFiles", L"ProgramFiles(x86)", L"ProgramW6432", L"LOCALAPPDATA"};
  for (const wchar_t* variable : carpetas) {
    wchar_t base[MAX_PATH] = L"";
    DWORD n = GetEnvironmentVariableW(variable, base, MAX_PATH);
    if (n == 0 || n >= MAX_PATH) continue;
    for (const wchar_t* sub : {L"\\NVDA\\", L"\\NVDA\\lib\\"}) {
      for (const wchar_t* nombre : nombres) {
        guardado = LoadLibraryW((std::wstring(base) + sub + nombre).c_str());
        if (guardado) return guardado;
      }
    }
  }
  // 3. Por si alguien la dejó junto al programa o en el PATH.
  for (const wchar_t* nombre : nombres) {
    guardado = LoadLibraryW(nombre);
    if (guardado) return guardado;
  }
  return nullptr;
}

void prepararVoz() {
  std::lock_guard<std::mutex> g(candadoVoz);
  cargarClienteNvda();
}

void hablar(HWND, const std::wstring& texto) {
  // Solo NVDA, y solo si está abierto (pedido de Ana, dic-2026): el respaldo UIA hacía
  // hablar al Narrador de Windows y no le gusta. Si NVDA no está corriendo, no se dice nada.
  if (texto.empty()) return;
  // Si otro hilo está hablando, este no espera: un aviso de voz nunca puede trabar al audio ni a la
  // interfaz. Se saltea el aviso y sigue.
  std::unique_lock<std::mutex> g(candadoVoz, std::try_to_lock);
  if (!g.owns_lock()) { anotar("voz: ocupada, el aviso se salteo"); return; }
  HMODULE m = cargarClienteNvda();
  if (!m) { anotar("voz: no se encontro la biblioteca de NVDA, no se dijo nada"); return; }
  OlNvTest test = (OlNvTest)GetProcAddress(m, "nvdaController_testIfRunning");
  OlNvSpeak speak = (OlNvSpeak)GetProcAddress(m, "nvdaController_speakText");
  if (!test || !speak) { anotar("voz: la biblioteca de NVDA no tiene las funciones esperadas"); return; }
  const int r = test();
  if (r != 0) { anotar("voz: NVDA no esta corriendo, no se dijo nada"); return; }
  const int s2 = speak(texto.c_str());
  if (s2 != 0) anotar("voz: NVDA no acepto el aviso");
}
}


#else
// Linux: el aviso sale por speech-dispatcher, que es el canal que usa Orca (el lector de Linux).
// Sin lector configurado no se dice nada, igual que en Windows sin NVDA.
#include <olp/voz.h>
#include <string>
#include <cstdio>
#include <cstdlib>
#include <sys/wait.h>
#include <unistd.h>
namespace olp {
static bool hayLector() {
  // Orca corriendo, o speech-dispatcher disponible: es el equivalente de "NVDA está abierto".
  if (system("pgrep -x orca >/dev/null 2>&1") == 0) return true;
  return system("command -v spd-say >/dev/null 2>&1") == 0;
}
void prepararVoz() {}

void hablar(const std::wstring& texto) {
  if (texto.empty() || !hayLector()) return;
  std::string t; for (wchar_t c : texto) t += (char)(c < 128 ? c : '?');
  if (fork() == 0) { execlp("spd-say", "spd-say", "-w", "-m", "all", t.c_str(), (char*)nullptr); _exit(127); }
  else waitpid(-1, nullptr, WNOHANG);
}
}
#endif

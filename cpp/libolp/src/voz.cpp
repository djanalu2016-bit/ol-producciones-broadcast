#include <olp/voz.h>
#ifdef _WIN32
namespace olp {
typedef int (WINAPI* OlNvTest)();
typedef int (WINAPI* OlNvSpeak)(const wchar_t*);
void hablar(HWND, const std::wstring& texto) {
  // Solo NVDA, y solo si está abierto (pedido de Ana, dic-2026): el respaldo UIA hacía
  // hablar al Narrador de Windows y no le gusta. Si NVDA no está corriendo, no se dice nada.
  if (texto.empty()) return;
  HMODULE m = LoadLibraryW(L"nvdaControllerClient64.dll");
  if (!m) return;
  OlNvTest test = (OlNvTest)GetProcAddress(m, "nvdaController_testIfRunning");
  OlNvSpeak speak = (OlNvSpeak)GetProcAddress(m, "nvdaController_speakText");
  if (test && speak && test() == 0) speak(texto.c_str());
  FreeLibrary(m);
}
}


#else
// Linux: el aviso sale por speech-dispatcher, que es el canal que usa Orca (el lector de Linux).
// Sin lector configurado no se dice nada, igual que en Windows sin NVDA.
#include <olp/voz.h>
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
void hablar(const std::wstring& texto) {
  if (texto.empty() || !hayLector()) return;
  std::string t; for (wchar_t c : texto) t += (char)(c < 128 ? c : '?');
  if (fork() == 0) { execlp("spd-say", "spd-say", "-w", "-m", "all", t.c_str(), (char*)nullptr); _exit(127); }
  else waitpid(-1, nullptr, WNOHANG);
}
}
#endif

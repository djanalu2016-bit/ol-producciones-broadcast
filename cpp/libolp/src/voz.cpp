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
#endif

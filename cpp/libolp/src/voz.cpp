#include <olp/voz.h>
#ifdef _WIN32
#include <objbase.h>
#include <unknwn.h>
#include <oleauto.h>
namespace olp {
// Declaraciones manuales para no depender de las cabeceras de UI Automation:
// el objeto real lo crea Windows; solo usamos IUnknown (Release) y pasamos el puntero tal cual.
struct OlUiaProvider : public IUnknown { };
extern "C" {
  HRESULT __stdcall UiaHostProviderFromHwnd(HWND hwnd, OlUiaProvider** pp);
  HRESULT __stdcall UiaRaiseNotificationEvent(OlUiaProvider* p, int kind, int processing, OLECHAR* display, OLECHAR* activity);
}
typedef int (WINAPI* OlNvTest)();
typedef int (WINAPI* OlNvSpeak)(const wchar_t*);
void hablar(HWND ventana, const std::wstring& texto) {
  if (texto.empty()) return;
  HMODULE m = LoadLibraryW(L"nvdaControllerClient64.dll");
  if (m) {
    OlNvTest test = (OlNvTest)GetProcAddress(m, "nvdaController_testIfRunning");
    OlNvSpeak speak = (OlNvSpeak)GetProcAddress(m, "nvdaController_speakText");
    bool dijo = false;
    if (test && speak && test() == 0) dijo = speak(texto.c_str()) == 0;
    FreeLibrary(m);
    if (dijo) return;
  }
  if (!ventana) return;
  OlUiaProvider* p = nullptr;
  if (UiaHostProviderFromHwnd(ventana, &p) >= 0 && p) {
    OLECHAR* b = SysAllocString(texto.c_str());
    UiaRaiseNotificationEvent(p, 5 /* NotificationKind_ActionCompleted */, 4 /* NotificationProcessing_ImportantMostRecent */, b, (OLECHAR*)L"");
    if (b) SysFreeString(b);
    p->Release();
  }
}
}
#endif

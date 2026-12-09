// Ol Producciones (radios), versión C++ oficial para Windows (sustituye a la versión C#).
// Lista las emisoras del stations.json de la app oficial y las reproduce con Media Foundation (MFPlay).
#include <windows.h>
#include <commctrl.h>
#include <mfapi.h>
#include <mfplay.h>
#include <olp/http.h>
#include <olp/json.h>
#include <olp/voz.h>
#include <olp/a11y.h>
#include <olp/updater.h>
#include <string>
#include <vector>
#include <thread>
namespace olp { std::wstring widen(const std::string&); }

struct Emisora { std::wstring nombre, url; };
static HWND hMain, hList, hVol, hEstado;
static IMFPMediaPlayer* player = nullptr;
static std::vector<Emisora> emisoras;
static std::wstring actual;
static const wchar_t* URL_LISTA = L"https://raw.githubusercontent.com/djanalu2016-bit/ol-producciones-app/main/stations.json";
static const wchar_t* URL_VERSION = L"https://raw.githubusercontent.com/djanalu2016-bit/ol-producciones-app/main/version-windows.json";
static const char* VERSION = "1.14.1";

class Eventos : public IMFPMediaPlayerCallback {
public:
  HRESULT STDMETHODCALLTYPE QueryInterface(REFIID r, void** p) { if (r == IID_IUnknown || r == __uuidof(IMFPMediaPlayerCallback)) { *p = this; return S_OK; } *p = nullptr; return E_NOINTERFACE; }
  ULONG STDMETHODCALLTYPE AddRef() { return 1; }
  ULONG STDMETHODCALLTYPE Release() { return 1; }
  void STDMETHODCALLTYPE OnMediaPlayerEvent(MFP_EVENT_HEADER* h) { if (h && FAILED(h->hrEvent)) PostMessageW(hMain, WM_APP + 2, 0, 0); }
};
static Eventos eventos;

static void detener(bool avisar) {
  if (player) { player->Stop(); player->Shutdown(); player->Release(); player = nullptr; }
  actual.clear();
  if (avisar) { SetWindowTextW(hEstado, L"Detenido."); olp::hablar(hMain, L"Emisora detenida."); }
}

static void reproducir(int i) {
  if (i < 0 || i >= (int)emisoras.size()) return;
  detener(false);
  const std::wstring nombre = emisoras[i].nombre, url = emisoras[i].url;
  SetWindowTextW(hEstado, (L"Cargando: " + nombre).c_str());
  olp::hablar(hMain, L"Cargando " + nombre);
  IMFPMediaPlayer* p = nullptr;
  HRESULT hr = MFPCreateMediaPlayer(url.c_str(), TRUE, MFP_OPTION_NONE, &eventos, nullptr, &p);
  if (FAILED(hr) || !p) { SetWindowTextW(hEstado, L"No se pudo reproducir."); olp::hablar(hMain, L"No se pudo reproducir " + nombre); return; }
  player = p; actual = nombre;
  player->SetVolume((float)SendMessageW(hVol, TBM_GETPOS, 0, 0) / 100.0f);
  SetWindowTextW(hEstado, (L"Sonando: " + nombre).c_str());
  olp::hablar(hMain, L"Sonando " + nombre);
}

static std::wstring carpetaExe() {
  wchar_t b[MAX_PATH]; GetModuleFileNameW(nullptr, b, MAX_PATH);
  std::wstring s = b; size_t k = s.find_last_of(L"\\/");
  return k == std::wstring::npos ? L"." : s.substr(0, k);
}
static std::string leerArchivo(const std::wstring& ruta) {
  HANDLE f = CreateFileW(ruta.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
  if (f == INVALID_HANDLE_VALUE) return "";
  std::string r; char buf[16384]; DWORD n = 0;
  while (ReadFile(f, buf, sizeof buf, &n, nullptr) && n) r.append(buf, n);
  CloseHandle(f); return r;
}

static void cargarLista() {
  std::string t = olp::httpGet(URL_LISTA, 15000);
  if (t.empty()) t = leerArchivo(carpetaExe() + L"\\estaciones.json");
  bool ok = false; olp::Json j = olp::Json::parse(t, &ok);
  if (ok && j.type == olp::Json::Array)
    for (const auto& e : j.a) {
      Emisora x{ olp::widen(e.at("name").str()), olp::widen(e.at("url").str()) };
      if (!x.nombre.empty() && !x.url.empty()) emisoras.push_back(x);
    }
  PostMessageW(hMain, WM_APP + 1, 0, 0);
}

static LRESULT CALLBACK listProc(HWND h, UINT m, WPARAM w, LPARAM l, UINT_PTR, DWORD_PTR) {
  if (m == WM_GETDLGCODE) return DLGC_WANTALLKEYS | DefSubclassProc(h, m, w, l);
  if (m == WM_KEYDOWN) {
    int sel = (int)SendMessageW(h, LB_GETCURSEL, 0, 0);
    if (w == VK_RETURN || w == 'P') { reproducir(sel); return 0; }
    if (w == 'S') { detener(true); return 0; }
    if (w == VK_F11) { olp::hablar(hMain, actual.empty() ? L"No suena nada." : L"Suena: " + actual); return 0; }
  }
  return DefSubclassProc(h, m, w, l);
}

static LRESULT CALLBACK proc(HWND h, UINT m, WPARAM w, LPARAM l) {
  if (m == WM_APP + 1) {
    SendMessageW(hList, LB_RESETCONTENT, 0, 0);
    for (const auto& e : emisoras) SendMessageW(hList, LB_ADDSTRING, 0, (LPARAM)e.nombre.c_str());
    if (!emisoras.empty()) SendMessageW(hList, LB_SETCURSEL, 0, 0);
    std::wstring t = emisoras.empty() ? L"No se pudo cargar la lista de emisoras." : L"Lista lista: " + std::to_wstring(emisoras.size()) + L" emisoras. Enter reproduce, S detiene.";
    SetWindowTextW(hEstado, t.c_str()); olp::hablar(hMain, t);
    return 0;
  }
  if (m == WM_APP + 2) { // error del reproductor
    if (player) { player->Shutdown(); player->Release(); player = nullptr; }
    SetWindowTextW(hEstado, L"No se pudo reproducir."); olp::hablar(hMain, L"No se pudo reproducir " + actual); actual.clear();
    return 0;
  }
  if (m == WM_HSCROLL && (HWND)l == hVol) { if (player) player->SetVolume((float)SendMessageW(hVol, TBM_GETPOS, 0, 0) / 100.0f); return 0; }
  if (m == WM_SIZE) {
    int an = LOWORD(l), al = HIWORD(l);
    MoveWindow(hList, 8, 8, an - 16, al - 90, TRUE);
    MoveWindow(hVol, 8, al - 72, an - 16, 28, TRUE);
    MoveWindow(hEstado, 8, al - 38, an - 16, 26, TRUE);
    return 0;
  }
  if (m == WM_DESTROY) { detener(false); PostQuitMessage(0); return 0; }
  return DefWindowProcW(h, m, w, l);
}

int WINAPI wWinMain(HINSTANCE hi, HINSTANCE, PWSTR, int show) {
  CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
  MFStartup(MF_VERSION, MFSTARTUP_FULL);
  INITCOMMONCONTROLSEX ic = { sizeof ic, ICC_BAR_CLASSES | ICC_STANDARD_CLASSES | ICC_LISTVIEW_CLASSES }; InitCommonControlsEx(&ic);
  WNDCLASSW wc = {}; wc.lpfnWndProc = proc; wc.hInstance = hi; wc.lpszClassName = L"OlpRadiosCpp"; wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1); wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
  RegisterClassW(&wc);
  hMain = CreateWindowW(wc.lpszClassName, L"Ol Producciones", WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT, 720, 520, nullptr, nullptr, hi, nullptr);
  hList = CreateWindowExW(WS_EX_CLIENTEDGE, L"LISTBOX", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_VSCROLL | LBS_NOTIFY, 8, 8, 100, 100, hMain, (HMENU)100, hi, nullptr);
  olp::setAccessibleName(hList, L"Lista de emisoras. Enter reproduce la elegida, S detiene, F 11 dice qué suena");
  hVol = CreateWindowW(TRACKBAR_CLASSW, L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | TBS_HORZ, 8, 8, 100, 28, hMain, (HMENU)101, hi, nullptr);
  SendMessageW(hVol, TBM_SETRANGE, TRUE, MAKELPARAM(0, 100)); SendMessageW(hVol, TBM_SETPOS, TRUE, 80); SendMessageW(hVol, TBM_SETPAGESIZE, 0, 10);
  olp::setAccessibleName(hVol, L"Volumen en porcentaje");
  hEstado = CreateWindowExW(0, L"EDIT", L"Cargando la lista de emisoras...", WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_READONLY | ES_AUTOHSCROLL, 8, 8, 100, 26, hMain, (HMENU)102, hi, nullptr);
  olp::setAccessibleName(hEstado, L"Estado");
  SetWindowSubclass(hList, listProc, 1, 0);
  ShowWindow(hMain, show);
  olp::autoActualizarSilencioso(hMain, URL_VERSION, VERSION);
  std::thread(cargarLista).detach();
  MSG msg; while (GetMessageW(&msg, nullptr, 0, 0)) { if (!IsDialogMessageW(hMain, &msg)) { TranslateMessage(&msg); DispatchMessageW(&msg); } }
  return 0;
}

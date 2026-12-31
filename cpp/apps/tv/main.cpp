// Ol Producciones TV, versión C++ oficial para Windows.
// Lee el catalog.json de la app (canales, películas, series y caricaturas de fuentes libres) y los reproduce con Media Foundation (MFPlay).
#include <windows.h>
#include <commctrl.h>
#include <mfapi.h>
#include <mfplay.h>
#include <olp/json.h>
#include <olp/voz.h>
#include <olp/a11y.h>
#include <olp/updater.h>
#include <string>
static const wchar_t* URL_VERSION = L"https://raw.githubusercontent.com/djanalu2016-bit/ol-producciones-app/main/version-tv.json";
static const char* VERSION = "1.0.3";
#include <string>
#include <vector>
namespace olp { std::wstring widen(const std::string&); }

struct Item { std::wstring titulo, url; };
struct Seccion { std::wstring nombre; std::vector<Item> items; };
static HWND hMain, hSeccion, hList, hVideo, hVol, hEstado;
static IMFPMediaPlayer* player = nullptr;
static std::vector<Seccion> secciones;
static std::wstring actual;

class Eventos : public IMFPMediaPlayerCallback {
public:
  HRESULT STDMETHODCALLTYPE QueryInterface(REFIID r, void** p) { if (r == IID_IUnknown || r == __uuidof(IMFPMediaPlayerCallback)) { *p = this; return S_OK; } *p = nullptr; return E_NOINTERFACE; }
  ULONG STDMETHODCALLTYPE AddRef() { return 1; }
  ULONG STDMETHODCALLTYPE Release() { return 1; }
  void STDMETHODCALLTYPE OnMediaPlayerEvent(MFP_EVENT_HEADER* h) { if (h && FAILED(h->hrEvent)) PostMessageW(hMain, WM_APP + 2, 0, 0); }
};
static Eventos eventos;

static int seccionSel() { int s = (int)SendMessageW(hSeccion, CB_GETCURSEL, 0, 0); return s < 0 ? 0 : s; }

static void detener(bool avisar) {
  if (player) { player->Stop(); player->Shutdown(); player->Release(); player = nullptr; }
  actual.clear();
  ShowWindow(hVideo, SW_HIDE);
  if (avisar) { SetWindowTextW(hEstado, L"Detenido."); olp::hablar(hMain, L"Reproducción detenida."); SetFocus(hList); }
}

static void reproducir(int i) {
  int s = seccionSel();
  if (s >= (int)secciones.size() || i < 0 || i >= (int)secciones[s].items.size()) return;
  detener(false);
  const std::wstring titulo = secciones[s].items[i].titulo, url = secciones[s].items[i].url;
  SetWindowTextW(hEstado, (L"Cargando: " + titulo).c_str());
  olp::hablar(hMain, L"Cargando " + titulo);
  ShowWindow(hVideo, SW_SHOW);
  IMFPMediaPlayer* p = nullptr;
  HRESULT hr = MFPCreateMediaPlayer(url.c_str(), TRUE, MFP_OPTION_NONE, &eventos, hVideo, &p);
  if (FAILED(hr) || !p) { ShowWindow(hVideo, SW_HIDE); SetWindowTextW(hEstado, L"No se pudo reproducir."); olp::hablar(hMain, L"No se pudo reproducir " + titulo); return; }
  player = p; actual = titulo;
  player->SetVolume((float)SendMessageW(hVol, TBM_GETPOS, 0, 0) / 100.0f);
  SetWindowTextW(hEstado, (L"Viendo: " + titulo).c_str());
  olp::hablar(hMain, L"Viendo " + titulo);
}

static void rellenar() {
  int s = seccionSel();
  SendMessageW(hList, LB_RESETCONTENT, 0, 0);
  if (s >= (int)secciones.size()) return;
  for (const auto& it : secciones[s].items) SendMessageW(hList, LB_ADDSTRING, 0, (LPARAM)it.titulo.c_str());
  if (!secciones[s].items.empty()) SendMessageW(hList, LB_SETCURSEL, 0, 0);
  std::wstring t = secciones[s].nombre + L": " + std::to_wstring(secciones[s].items.size()) + L" elementos. Enter reproduce, S detiene.";
  SetWindowTextW(hEstado, t.c_str());
}

static std::wstring carpetaExe() {
  wchar_t b[MAX_PATH]; GetModuleFileNameW(nullptr, b, MAX_PATH);
  std::wstring s = b; size_t k = s.find_last_of(L"\\/");
  return k == std::wstring::npos ? L"." : s.substr(0, k);
}
static std::string leerArchivo(const std::wstring& ruta) {
  HANDLE f = CreateFileW(ruta.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
  if (f == INVALID_HANDLE_VALUE) return "";
  std::string r; char buf[65536]; DWORD n = 0;
  while (ReadFile(f, buf, sizeof buf, &n, nullptr) && n) r.append(buf, n);
  CloseHandle(f); return r;
}

static void cargarCatalogo() {
  std::string t = leerArchivo(carpetaExe() + L"\\catalog.json");
  bool ok = false; olp::Json j = olp::Json::parse(t, &ok);
  if (!ok || j.type != olp::Json::Object) { SetWindowTextW(hEstado, L"No se encontró el catálogo (catalog.json)."); olp::hablar(hMain, L"No se encontró el catálogo."); return; }
  const struct { const char* clave; const wchar_t* nombre; } defs[] = {
    { "canales", L"Canales de televisión" }, { "peliculas", L"Películas" }, { "series", L"Series" },
    { "munequitos", L"Caricaturas" }, { "canales_munequitos", L"Canales de caricaturas" },
  };
  for (const auto& d : defs) {
    Seccion sec; sec.nombre = d.nombre;
    const olp::Json& arr = j.at(d.clave);
    if (arr.type == olp::Json::Array)
      for (const auto& e : arr.a) {
        std::wstring t2 = olp::widen(e.at("t").str()), u = olp::widen(e.at("u").str());
        std::wstring p = olp::widen(e.at("p").str());
        if (!p.empty()) t2 += L" (" + p + L")";
        if (!t2.empty() && !u.empty()) sec.items.push_back({ t2, u });
      }
    secciones.push_back(sec);
  }
  for (const auto& s : secciones) SendMessageW(hSeccion, CB_ADDSTRING, 0, (LPARAM)s.nombre.c_str());
  SendMessageW(hSeccion, CB_SETCURSEL, 0, 0);
  rellenar();
  olp::hablar(hMain, L"Ol Producciones TV, versión " + olp::widen(VERSION) + L", lista. Elige sección y contenido; Enter reproduce, S detiene.");
}

static LRESULT CALLBACK listProc(HWND h, UINT m, WPARAM w, LPARAM l, UINT_PTR, DWORD_PTR) {
  if (m == WM_GETDLGCODE) return DLGC_WANTALLKEYS | DefSubclassProc(h, m, w, l);
  if (m == WM_KEYDOWN) {
    int sel = (int)SendMessageW(h, LB_GETCURSEL, 0, 0);
    if (w == VK_RETURN || w == 'P') { reproducir(sel); return 0; }
    if (w == 'S') { detener(true); return 0; }
    if (w == VK_F11) { olp::hablar(hMain, actual.empty() ? L"No se ve nada." : L"Viendo: " + actual); return 0; }
  }
  return DefSubclassProc(h, m, w, l);
}

static LRESULT CALLBACK proc(HWND h, UINT m, WPARAM w, LPARAM l) {
  if (m == WM_APP + 2) { // error del reproductor
    if (player) { player->Shutdown(); player->Release(); player = nullptr; }
    ShowWindow(hVideo, SW_HIDE);
    SetWindowTextW(hEstado, L"No se pudo reproducir."); olp::hablar(hMain, L"No se pudo reproducir " + actual); actual.clear();
    return 0;
  }
  if (m == WM_COMMAND && HIWORD(w) == CBN_SELCHANGE && (HWND)l == hSeccion) { detener(false); rellenar(); olp::hablar(hMain, secciones[seccionSel()].nombre); return 0; }
  if (m == WM_HSCROLL && (HWND)l == hVol) { if (player) player->SetVolume((float)SendMessageW(hVol, TBM_GETPOS, 0, 0) / 100.0f); return 0; }
  if (m == WM_SIZE) {
    int an = LOWORD(l), al = HIWORD(l), izq = 400;
    MoveWindow(hSeccion, 8, 8, izq - 16, 400, TRUE);
    MoveWindow(hList, 8, 40, izq - 16, al - 122, TRUE);
    MoveWindow(hVideo, izq, 8, an - izq - 8, al - 82, TRUE);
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
  WNDCLASSW wc = {}; wc.lpfnWndProc = proc; wc.hInstance = hi; wc.lpszClassName = L"OlpTvCpp"; wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1); wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
  RegisterClassW(&wc);
  std::wstring tituloVentana = L"Ol Producciones TV " + olp::widen(VERSION);
  hMain = CreateWindowW(wc.lpszClassName, tituloVentana.c_str(), WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT, 980, 620, nullptr, nullptr, hi, nullptr);
  hSeccion = CreateWindowW(L"COMBOBOX", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | CBS_DROPDOWNLIST | WS_VSCROLL, 8, 8, 384, 400, hMain, (HMENU)200, hi, nullptr);
  olp::setAccessibleName(hSeccion, L"Sección");
  hList = CreateWindowExW(WS_EX_CLIENTEDGE, L"LISTBOX", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_VSCROLL | LBS_NOTIFY, 8, 40, 384, 100, hMain, (HMENU)201, hi, nullptr);
  olp::setAccessibleName(hList, L"Lista de contenidos. Enter reproduce, S detiene, F 11 dice qué se ve");
  hVideo = CreateWindowW(L"STATIC", L"", WS_CHILD | SS_BLACKRECT | WS_BORDER, 400, 8, 100, 100, hMain, (HMENU)202, hi, nullptr);
  hVol = CreateWindowW(TRACKBAR_CLASSW, L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | TBS_HORZ, 8, 8, 100, 28, hMain, (HMENU)203, hi, nullptr);
  SendMessageW(hVol, TBM_SETRANGE, TRUE, MAKELPARAM(0, 100)); SendMessageW(hVol, TBM_SETPOS, TRUE, 80); SendMessageW(hVol, TBM_SETPAGESIZE, 0, 10);
  olp::setAccessibleName(hVol, L"Volumen en porcentaje");
  hEstado = CreateWindowExW(0, L"EDIT", L"Cargando el catálogo...", WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_READONLY | ES_AUTOHSCROLL, 8, 8, 100, 26, hMain, (HMENU)204, hi, nullptr);
  olp::setAccessibleName(hEstado, L"Estado");
  SetWindowSubclass(hList, listProc, 1, 0);
  ShowWindow(hMain, show);
  olp::autoActualizarSilencioso(hMain, URL_VERSION, VERSION);
  cargarCatalogo();
  MSG msg; while (GetMessageW(&msg, nullptr, 0, 0)) { if (!IsDialogMessageW(hMain, &msg)) { TranslateMessage(&msg); DispatchMessageW(&msg); } }
  return 0;
}

// Ol Producciones Broadcaster, versión C++ (fase 1).
// La ventana principal sigue la disposición de la ventana de referencia que pidió Ana: las dos
// listas lado a lado (Principal y Auxiliar), la zona de micrófonos, los botones R, la cartuchera de
// pisadores y el planificador de eventos. Configuración conserva el mapa de pestañas de la versión
// que está al aire; las secciones que todavía no tienen función existen igual y el lector lo avisa.
#include <windows.h>
#include <commctrl.h>
#include <commdlg.h>
#include <shellapi.h>
#include <objbase.h>
#include <mmsystem.h>

#include <olp/a11y.h>
#include <olp/config.h>
#include <olp/puente.h>
#include "emisor_directo.h"
#include <olp/registro.h>
#include <olp/updater.h>
#include <olp/voz.h>

#include <atomic>
#include <cstdio>
#include <exception>
#include <functional>
#include <string>
#include <fstream>
#include <vector>

#include "motor.h"

namespace olp { std::wstring widen(const std::string&); }

static const wchar_t* URL_VERSION = L"https://raw.githubusercontent.com/djanalu2016-bit/ol-producciones-broadcast/main/version-broadcaster-cpp.json";
// Versión del programa. Tiene que subir en cada publicación: el actualizador compara esta cadena
// con la del canal y, si la del canal es mayor, se actualiza solo.
static const char* VERSION = "1.0.22";
static const wchar_t* TEXTO_PENDIENTE =
    L"Pendiente: esta pestaña ya tiene su lugar en el mapa, pero la función todavía no está en la app. Se completa en una próxima tanda.";

static HWND hMain, hEstado, hLista[2], hVolRep, hVolGen, hGanMic, hMicro, hDuck, hEmitir, hGrabar, hVersion, hPicos, hConsultar, hResetPicos;
static HWND hCfg, hCfgTabs, hCfgServidor, hCfgPuerto, hCfgMonte, hCfgUsuario, hCfgClave, hCfgKbps, hCfgCarpeta, hCfgSalida, hCfgMicro, hCfgDuckPct;

static olpb::Motor motor;
static olp::Config cfg;
static int bandaActual = 0;
static std::string ultimaPista[2];
static bool ultimoEmision = false, ultimoGrabando = false;
static bool avisarPicos = false, saturacionAvisada = false;
static int avisosSalidaVistos = 0;   // para decir el aviso de la salida una sola vez
static DWORD ultimoAvisoPico = 0;

static std::string a8(const std::wstring& w) {
  if (w.empty()) return std::string();
  int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), nullptr, 0, nullptr, nullptr);
  std::string s(n, 0);
  WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), &s[0], n, nullptr, nullptr);
  return s;
}

static void decir(const std::wstring& texto) { olp::hablar(hMain, texto); }
static void pendiente(const wchar_t* que) { decir(std::wstring(L"Pendiente: ") + que + L" todavía no está en esta versión."); }

static void guardarAjustes() {
  cfg.masterVol = (int)SendMessageW(hVolGen, TBM_GETPOS, 0, 0);
  cfg.mainVol = (int)SendMessageW(hVolRep, TBM_GETPOS, 0, 0);
  cfg.micGain[0] = (int)SendMessageW(hGanMic, TBM_GETPOS, 0, 0);
  // La versión de prueba escribe su propio archivo: el ajustes.json de la versión C# no se toca.
  cfg.saveComo(cfg.dir() + "\\ajustes-cpp.json");
}

static std::vector<std::wstring> nombresSalidas() {
  std::vector<std::wstring> v;
  UINT n = waveOutGetNumDevs();
  for (UINT i = 0; i < n; i++) {
    WAVEOUTCAPSW c = {};
    if (waveOutGetDevCapsW(i, &c, sizeof c) == MMSYSERR_NOERROR) v.push_back(c.szPname);
  }
  return v;
}
static std::vector<std::wstring> nombresMicrofonos() {
  std::vector<std::wstring> v;
  UINT n = waveInGetNumDevs();
  for (UINT i = 0; i < n; i++) {
    WAVEINCAPSW c = {};
    if (waveInGetDevCapsW(i, &c, sizeof c) == MMSYSERR_NOERROR) v.push_back(c.szPname);
  }
  return v;
}
static int buscarNombre(const std::vector<std::wstring>& v, const std::wstring& n) {
  for (size_t i = 0; i < v.size(); i++) if (v[i] == n) return (int)i;
  return -1;
}
static std::string dispositivoSalidaDeConfig() {
  if (cfg.outDev[0].empty()) return "default";
  int i = buscarNombre(nombresSalidas(), olp::widen(cfg.outDev[0]));
  return i < 0 ? "default" : std::to_string(i);
}
static int indiceMicroDeConfig() {
  if (cfg.micDev[0].empty()) return -1;
  return buscarNombre(nombresMicrofonos(), olp::widen(cfg.micDev[0]));
}

// ---------- piezas de interfaz ----------
static HWND grupo(HWND padre, const wchar_t* nombre, int x, int y, int ancho, int alto) {
  // WS_EX_CONTROLPARENT: sin esto el recorrido con Tab no entra a los controles del recuadro.
  HWND g = CreateWindowExW(WS_EX_CONTROLPARENT, L"BUTTON", nombre, WS_CHILD | WS_VISIBLE | BS_GROUPBOX,
                           x, y, ancho, alto, padre, nullptr, nullptr, nullptr);
  olp::setAccessibleName(g, nombre);
  return g;
}
static HWND agregarPestana(HWND tabs, const wchar_t* nombre) {
  TCITEMW it = {};
  it.mask = TCIF_TEXT;
  it.pszText = (LPWSTR)nombre;
  int i = (int)SendMessageW(tabs, TCM_GETITEMCOUNT, 0, 0);
  SendMessageW(tabs, TCM_INSERTITEMW, (WPARAM)i, (LPARAM)&it);
  // La página también es contenedor de recorrido: sus controles tienen que ser alcanzables con Tab.
  HWND pagina = CreateWindowExW(WS_EX_CONTROLPARENT, L"STATIC", L"", WS_CHILD | WS_CLIPCHILDREN, 4, 26, 10, 10, tabs, nullptr, nullptr, nullptr);
  it.mask = TCIF_PARAM;
  it.lParam = (LPARAM)pagina;
  SendMessageW(tabs, TCM_SETITEMW, (WPARAM)i, (LPARAM)&it);
  return pagina;
}
static void mostrarPestana(HWND tabs, int cual) {
  int n = (int)SendMessageW(tabs, TCM_GETITEMCOUNT, 0, 0);
  for (int i = 0; i < n; i++) {
    TCITEMW it = {};
    it.mask = TCIF_PARAM;
    if (!SendMessageW(tabs, TCM_GETITEMW, (WPARAM)i, (LPARAM)&it) || !it.lParam) continue;
    HWND p = (HWND)it.lParam;
    if (i == cual) {
      RECT r;
      GetClientRect(tabs, &r);
      SendMessageW(tabs, TCM_ADJUSTRECT, FALSE, (LPARAM)&r);
      SetWindowPos(p, nullptr, r.left, r.top, r.right - r.left, r.bottom - r.top, SWP_NOZORDER);
      ShowWindow(p, SW_SHOW);
    } else {
      ShowWindow(p, SW_HIDE);
    }
  }
}
static void avisarPendiente(HWND pagina, const wchar_t* nombre) {
  HWND l = CreateWindowW(L"STATIC", TEXTO_PENDIENTE, WS_CHILD | WS_VISIBLE | SS_LEFT, 16, 16, 780, 80, pagina, nullptr, nullptr, nullptr);
  olp::setAccessibleName(l, nombre);
}
static HWND subPestanas(HWND padre, const wchar_t* nombre, int x, int y, int ancho, int alto) {
  HWND t = CreateWindowExW(WS_EX_CONTROLPARENT, WC_TABCONTROLW, L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP,
                           x, y, ancho, alto, padre, nullptr, nullptr, nullptr);
  olp::setAccessibleName(t, nombre);
  return t;
}


// ---------- arranque con Windows y copias de seguridad ----------
static const wchar_t* CLAVE_RUN = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
// Nombre visible. La app vieja en C# se retiró, así que este es el programa definitivo y va sin
// ninguna palabra agregada: "Ol Producciones Broadcaster", igual que la carpeta y los accesos.
static const wchar_t* NOMBRE_VISIBLE = L"Ol Producciones Broadcaster";

// Marca de compilación. No es un número de versión: es la fecha y la hora en que se compiló este
// programa, para que Ana pueda decir cuál tiene instalado. Se dice con F12 y va en el título de la
// Configuración.
static std::wstring compilacion() {
  static const char* fecha = __DATE__;
  static const char* hora = __TIME__;
  static const char* meses[] = {"ene", "feb", "mar", "abr", "may", "jun",
                                "jul", "ago", "sep", "oct", "nov", "dic"};
  static const wchar_t* mesesL[] = {L"enero", L"febrero", L"marzo", L"abril", L"mayo", L"junio",
                                    L"julio", L"agosto", L"septiembre", L"octubre", L"noviembre",
                                    L"diciembre"};
  char mes[4] = {fecha[0], fecha[1], fecha[2], 0};
  int dia = (fecha[4] == ' ' ? 0 : fecha[4] - '0') * 10 + (fecha[5] - '0');
  int anio = (fecha[7] - '0') * 1000 + (fecha[8] - '0') * 100 + (fecha[9] - '0') * 10 + (fecha[10] - '0');
  int cual = 0;
  for (int i = 0; i < 12; ++i) {
    if (mes[0] == meses[i][0] && mes[1] == meses[i][1] && mes[2] == meses[i][2]) { cual = i; break; }
  }
  std::wstring h = olp::widen(std::string(hora).substr(0, 5));
  wchar_t texto[160];
  swprintf_s(texto, L"%d de %s de %d, %s", dia, mesesL[cual], anio, h.c_str());
  return texto;
}
static const wchar_t* VALOR_RUN = L"Ol Producciones Broadcaster C++";

static bool arrancaConWindows() {
  HKEY k;
  if (RegOpenKeyExW(HKEY_CURRENT_USER, CLAVE_RUN, 0, KEY_READ, &k) != ERROR_SUCCESS) return false;
  wchar_t v[1024];
  DWORD tam = sizeof v;
  bool hay = RegQueryValueExW(k, VALOR_RUN, nullptr, nullptr, (LPBYTE)v, &tam) == ERROR_SUCCESS;
  RegCloseKey(k);
  return hay;
}
static void ponerArranqueConWindows(bool activo) {
  HKEY k;
  if (RegCreateKeyExW(HKEY_CURRENT_USER, CLAVE_RUN, 0, nullptr, 0, KEY_WRITE, nullptr, &k, nullptr) != ERROR_SUCCESS) return;
  if (activo) {
    wchar_t exe[MAX_PATH];
    GetModuleFileNameW(nullptr, exe, MAX_PATH);
    std::wstring valor = L"\"" + std::wstring(exe) + L"\"";
    RegSetValueExW(k, VALOR_RUN, 0, REG_SZ, (const BYTE*)valor.c_str(), (DWORD)((valor.size() + 1) * sizeof(wchar_t)));
  } else {
    RegDeleteValueW(k, VALOR_RUN);
  }
  RegCloseKey(k);
}
static std::string carpetaCopias() {
  std::string d = cfg.dir() + "\\Copias";
  CreateDirectoryA(d.c_str(), nullptr);
  return d;
}
static void crearCopiaSeguridad() {
  SYSTEMTIME st;
  GetLocalTime(&st);
  char nombre[64];
  sprintf_s(nombre, "ajustes-%04d%02d%02d-%02d%02d%02d.json", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
  std::string destino = carpetaCopias() + "\\" + nombre;
  if (CopyFileA((cfg.dir() + "\\ajustes-cpp.json").c_str(), destino.c_str(), FALSE))
    decir(L"Copia de seguridad creada: " + olp::widen(nombre));
  else
    decir(L"No se pudo crear la copia de seguridad.");
}
static void restaurarCopiaSeguridad() {
  std::vector<wchar_t> buffer(MAX_PATH, 0);
  OPENFILENAMEW of = {};
  of.lStructSize = sizeof(of);
  of.hwndOwner = hCfg ? hCfg : hMain;
  of.lpstrFilter = L"Copias (*.json)\0*.json\0Todos\0*.*\0";
  of.lpstrFile = buffer.data();
  of.nMaxFile = MAX_PATH;
  of.lpstrInitialDir = olp::widen(carpetaCopias()).c_str();
  of.Flags = OFN_FILEMUSTEXIST | OFN_EXPLORER;
  if (!GetSaveFileNameW(&of) && !GetOpenFileNameW(&of)) return;
  if (CopyFileW(buffer.data(), olp::widen(cfg.dir() + "\\ajustes-cpp.json").c_str(), FALSE))
    decir(L"Copia restaurada. Se aplica al volver a abrir el programa.");
  else
    decir(L"No se pudo restaurar la copia.");
}


// ---------- cartuchera de pisadores (mismas claves que la versión C#) ----------
// Cada pisador se guarda como "nombre|ruta|volumen" en la lista Pisadores de 80 lugares
// (8 páginas de 10). El volumen general está en pisVolGen.
static std::vector<std::string> leerPisadores() {
  std::vector<std::string> v(80, "||100");
  const olp::Json& j = cfg.extra.at("Pisadores");
  if (j.type == olp::Json::Array) {
    for (size_t i = 0; i < j.a.size() && i < v.size(); i++) v[i] = j.a[i].str("||100");
  }
  return v;
}
static void partesPisador(const std::string& entrada, std::string& nombre, std::string& ruta, int& volumen) {
  size_t p1 = entrada.find('|');
  size_t p2 = p1 == std::string::npos ? std::string::npos : entrada.find('|', p1 + 1);
  nombre = p1 == std::string::npos ? entrada : entrada.substr(0, p1);
  ruta = (p1 == std::string::npos || p2 == std::string::npos) ? std::string() : entrada.substr(p1 + 1, p2 - p1 - 1);
  volumen = 100;
  if (p2 != std::string::npos) {
    try { volumen = std::stoi(entrada.substr(p2 + 1)); } catch (...) { volumen = 100; }
  }
  if (volumen < 0) volumen = 0;
  if (volumen > 150) volumen = 150;
}
static int volumenGeneralPisadores() {
  int v = cfg.extra.at("pisVolGen").num(100);
  return v < 0 ? 0 : (v > 150 ? 150 : v);
}
// Toca el pisador del lugar indicado (0 a 9) de la página 1.
static void tocarPisador(int lugar) {
  std::vector<std::string> pis = leerPisadores();
  if (lugar < 0 || lugar >= 10) return;
  std::string nombre, ruta;
  int vol = 100;
  partesPisador(pis[lugar], nombre, ruta, vol);
  if (ruta.empty()) { decir(L"El pisador " + std::to_wstring(lugar + 1) + L" está sin asignar."); return; }
  int total = vol * volumenGeneralPisadores() / 100;
  std::string error;
  if (motor.pisar(ruta, total, error)) {
    decir(L"Pisador " + std::to_wstring(lugar + 1) + (nombre.empty() ? L"." : L": " + olp::widen(nombre)));
  } else {
    decir(L"No se pudo reproducir el pisador " + std::to_wstring(lugar + 1) + L": " + olp::widen(error));
  }
}


static void guardarPisadores(const std::vector<std::string>& lista) {
  olp::Json j;
  j.type = olp::Json::Array;
  for (const auto& x : lista) { olp::Json e; e.type = olp::Json::String; e.s = x; j.a.push_back(e); }
  cfg.extra.o["Pisadores"] = j;
  cfg.saveComo(cfg.dir() + "\\ajustes-cpp.json");
}
static HWND hPis;      // ventana de edición de pisadores
static HWND hPisPag, hPisLista;
static int paginaPis = 0;
static void refrescarCartuchera();
static void refrescarListaPisadores() {
  if (!hPisLista) return;
  SendMessageW(hPisLista, LB_RESETCONTENT, 0, 0);
  std::vector<std::string> pis = leerPisadores();
  for (int i = 0; i < 10; i++) {
    std::string nombre, ruta;
    int vol = 100;
    partesPisador(pis[paginaPis * 10 + i], nombre, ruta, vol);
    std::wstring t = std::to_wstring(i + 1) + L" - " + (ruta.empty() ? std::wstring(L"Sin asignar") : (nombre.empty() ? olp::widen(ruta) : olp::widen(nombre)));
    SendMessageW(hPisLista, LB_ADDSTRING, 0, (LPARAM)t.c_str());
  }
}
static void elegirArchivoPisador() {
  int sel = (int)SendMessageW(hPisLista, LB_GETCURSEL, 0, 0);
  if (sel < 0) { decir(L"Elegí primero un lugar de la lista."); return; }
  std::vector<wchar_t> buffer(MAX_PATH * 4, 0);
  OPENFILENAMEW of = {};
  of.lStructSize = sizeof(of);
  of.hwndOwner = hPis;
  of.lpstrFilter = L"Audio (*.mp3;*.wav;*.ogg)\0*.mp3;*.wav;*.ogg\0Todos\0*.*\0";
  of.lpstrFile = buffer.data();
  of.nMaxFile = MAX_PATH * 4 - 1;
  of.Flags = OFN_FILEMUSTEXIST | OFN_EXPLORER;
  if (!GetOpenFileNameW(&of)) return;
  std::wstring ruta = buffer.data();
  std::wstring nombre = ruta;
  size_t barra = nombre.find_last_of(L"\\/");
  if (barra != std::wstring::npos) nombre = nombre.substr(barra + 1);
  size_t punto = nombre.find_last_of(L'.');
  if (punto != std::wstring::npos) nombre = nombre.substr(0, punto);
  std::vector<std::string> pis = leerPisadores();
  pis[paginaPis * 10 + sel] = a8(nombre) + "|" + a8(ruta) + "|100";
  guardarPisadores(pis);
  refrescarListaPisadores();
  refrescarCartuchera();
  SendMessageW(hPisLista, LB_SETCURSEL, (WPARAM)sel, 0);
  decir(L"Pisador " + std::to_wstring(sel + 1) + L": " + nombre);
}
static void quitarPisador() {
  int sel = (int)SendMessageW(hPisLista, LB_GETCURSEL, 0, 0);
  if (sel < 0) return;
  std::vector<std::string> pis = leerPisadores();
  pis[paginaPis * 10 + sel] = "||100";
  guardarPisadores(pis);
  refrescarListaPisadores();
  refrescarCartuchera();
  SendMessageW(hPisLista, LB_SETCURSEL, (WPARAM)sel, 0);
  decir(L"Pisador " + std::to_wstring(sel + 1) + L" quedó sin asignar.");
}
static LRESULT CALLBACK procPisadores(HWND h, UINT m, WPARAM w, LPARAM l) {
  switch (m) {
    case WM_COMMAND:
      switch (LOWORD(w)) {
        case 601:
          if (HIWORD(w) == CBN_SELCHANGE) { paginaPis = (int)SendMessageW(hPisPag, CB_GETCURSEL, 0, 0); refrescarListaPisadores(); }
          return 0;
        case 603: elegirArchivoPisador(); return 0;
        case 604: quitarPisador(); return 0;
        case IDCANCEL: DestroyWindow(h); return 0;
      }
      return 0;
    case WM_CLOSE: DestroyWindow(h); return 0;
    case WM_DESTROY: hPis = nullptr; return 0;
  }
  return DefWindowProcW(h, m, w, l);
}
static void abrirPisadores() {
  if (hPis && IsWindow(hPis)) { SetForegroundWindow(hPis); return; }
  static bool registrada = false;
  if (!registrada) {
    WNDCLASSW wc = {};
    wc.lpfnWndProc = procPisadores; wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = L"OlpBroadcastPisadores";
    wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    RegisterClassW(&wc);
    registrada = true;
  }
  std::wstring tituloPis = std::wstring(L"Pisadores - ") + NOMBRE_VISIBLE;
  hPis = CreateWindowExW(WS_EX_CONTROLPARENT, L"OlpBroadcastPisadores", tituloPis.c_str(),
                         WS_OVERLAPPEDWINDOW, 180, 140, 760, 520, hMain, nullptr, GetModuleHandleW(nullptr), nullptr);
  CreateWindowW(L"STATIC", L"Página", WS_CHILD | WS_VISIBLE, 12, 16, 80, 22, hPis, nullptr, nullptr, nullptr);
  hPisPag = CreateWindowW(L"COMBOBOX", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | CBS_DROPDOWNLIST | WS_VSCROLL, 96, 12, 200, 260, hPis, (HMENU)601, nullptr, nullptr);
  olp::setAccessibleName(hPisPag, L"Página de la cartuchera");
  for (int i = 1; i <= 8; i++) { wchar_t t[16]; swprintf_s(t, L"Página %d", i); SendMessageW(hPisPag, CB_ADDSTRING, 0, (LPARAM)t); }
  SendMessageW(hPisPag, CB_SETCURSEL, 0, 0);
  hPisLista = CreateWindowExW(WS_EX_CLIENTEDGE, L"LISTBOX", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_VSCROLL, 12, 52, 460, 400, hPis, (HMENU)602, nullptr, nullptr);
  olp::setAccessibleName(hPisLista, L"Pisadores de la página");
  CreateWindowW(L"BUTTON", L"Elegir archivo...", WS_CHILD | WS_VISIBLE | WS_TABSTOP, 488, 52, 240, 36, hPis, (HMENU)603, nullptr, nullptr);
  CreateWindowW(L"BUTTON", L"Quitar", WS_CHILD | WS_VISIBLE | WS_TABSTOP, 488, 96, 240, 36, hPis, (HMENU)604, nullptr, nullptr);
  CreateWindowW(L"BUTTON", L"Cerrar", WS_CHILD | WS_VISIBLE | WS_TABSTOP, 488, 416, 240, 36, hPis, (HMENU)IDCANCEL, nullptr, nullptr);
  paginaPis = 0;
  refrescarListaPisadores();
  ShowWindow(hPis, SW_SHOW);
  SetFocus(hPisLista);
}
static void refrescarCartuchera() {
  std::vector<std::string> pis = leerPisadores();
  for (int i = 0; i < 10; i++) {
    std::string nombre, ruta;
    int vol = 100;
    partesPisador(pis[i], nombre, ruta, vol);
    std::wstring etiqueta = std::to_wstring(i + 1) + L" - " + (ruta.empty() ? std::wstring(L"Sin asignar") : (nombre.empty() ? olp::widen(ruta) : olp::widen(nombre)));
    HWND b = GetDlgItem(hMain, 372 + i);
    if (b) { SetWindowTextW(b, etiqueta.c_str()); olp::setAccessibleName(b, etiqueta.c_str()); }
  }
}

// ---------- Configuración: cinco secciones, armado por sección ----------
// Cada sección se arma la PRIMERA vez que se elige, y cada subpestaña la primera vez que se
// elige. No se crea todo de antemano ni se mueve ninguna página después de creada: mover
// páginas ya creadas es lo que dejaba paneles vacíos en la versión anterior.
static const int NUM_SECCIONES = 5;
static const wchar_t* NOMBRE_SECCION[NUM_SECCIONES] = { L"Sistema", L"Audio", L"Red", L"Locuciones", L"Fundidos" };
static const wchar_t* NOMBRE_SUB[NUM_SECCIONES][9] = {
  { L"Opciones de inicio y actualización", L"Idioma", L"Reproductores", L"Planificador", L"Rendimiento y estabilidad", L"Registros", L"Accesibilidad", L"Plugins VST", nullptr },
  { L"Entradas", L"Salidas", L"Ducking", L"OL Radio Procesor", L"Grabador local", nullptr },
  { L"Encoders", L"DNS dinámico", L"Sincronización de hora", nullptr },
  { L"Locuciones horarias", L"Tocks horarios", L"Presentador automático", L"Pisadores automáticos", L"Publicidad", L"Informativo", L"Promos", L"Programas enlatados", L"Auto intros" },
  { nullptr }
};
static const wchar_t* AYUDA_SECCION[NUM_SECCIONES] = {
  L"Sistema: cómo se abre el programa y cómo se actualiza, el idioma, los avisos de los reproductores, el rendimiento, los registros, la accesibilidad y los plugins VST.",
  L"Audio: micrófonos y líneas, salidas de sonido, atenuación de la música por voz, el procesador y el grabador local.",
  L"Red: los datos de los servidores donde se emite, el DNS dinámico y la sincronización de hora.",
  L"Locuciones: locuciones horarias, tocks, presentador automático, pisadores, publicidad, informativo, promos y programas enlatados.",
  L"Fundidos: fundidos de entrada y salida, solapamiento entre pistas y corte de silencios."
};

static HWND hSecPag[NUM_SECCIONES];
static HWND hSecTabs[NUM_SECCIONES];
static HWND hSubPag[NUM_SECCIONES][9];
static bool secArmada[NUM_SECCIONES];
static bool subArmada[NUM_SECCIONES][9];
static int seccionElegida = 0;

// --- piezas cortas, todas con nombre accesible ---
static HWND etiqueta(HWND p, const wchar_t* t, int x, int y, int w) {
  HWND l = CreateWindowW(L"STATIC", t, WS_CHILD | WS_VISIBLE | SS_LEFT, x, y, w, 22, p, nullptr, nullptr, nullptr);
  olp::setAccessibleName(l, t);
  return l;
}
static HWND casilla(HWND p, const wchar_t* t, int id, int x, int y, bool marcada) {
  HWND c = CreateWindowW(L"BUTTON", t, WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_AUTOCHECKBOX, x, y, 760, 26, p, (HMENU)(INT_PTR)id, nullptr, nullptr);
  olp::setAccessibleName(c, t);
  if (marcada) SendMessageW(c, BM_SETCHECK, BST_CHECKED, 0);
  return c;
}
static HWND campoTexto(HWND p, const wchar_t* nombre, int id, int x, int y, int w, const std::wstring& valor) {
  HWND e = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", valor.c_str(), WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL, x, y, w, 26, p, (HMENU)(INT_PTR)id, nullptr, nullptr);
  olp::setAccessibleName(e, nombre);
  return e;
}
static HWND boton(HWND p, const wchar_t* t, int id, int x, int y, int w) {
  HWND b = CreateWindowW(L"BUTTON", t, WS_CHILD | WS_VISIBLE | WS_TABSTOP, x, y, w, 32, p, (HMENU)(INT_PTR)id, nullptr, nullptr);
  olp::setAccessibleName(b, t);
  return b;
}
static HWND comboConNombre(HWND p, const wchar_t* nombre, int id, int x, int y, int w) {
  HWND c = CreateWindowW(L"COMBOBOX", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | CBS_DROPDOWNLIST | WS_VSCROLL, x, y, w, 240, p, (HMENU)(INT_PTR)id, nullptr, nullptr);
  olp::setAccessibleName(c, nombre);
  return c;
}
static int cuantasSub(int sec) { int n = 0; while (n < 9 && NOMBRE_SUB[sec][n]) n++; return n; }
static void guardarAjustesCpp() { cfg.saveComo(cfg.dir() + "\\ajustes-cpp.json"); }

static bool arranqueConWindows() {
  HKEY k;
  if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Run", 0, KEY_READ, &k) != ERROR_SUCCESS) return false;
  wchar_t v[512]; DWORD n = sizeof(v);
  bool hay = RegQueryValueExW(k, L"Ol Producciones Broadcaster C++", nullptr, nullptr, (LPBYTE)v, &n) == ERROR_SUCCESS;
  RegCloseKey(k);
  return hay;
}

// --- contenido de cada subpestaña: se arma solo cuando se elige ---
static void armarSub(int sec, int sub) {
  if (sec < 0 || sec >= NUM_SECCIONES || sub < 0 || sub >= 9) return;
  if (subArmada[sec][sub]) return;
  HWND p = hSubPag[sec][sub];
  if (!p) return;
  if (sec == 0 && sub == 0) {
    casilla(p, L"Abrir el programa al encender Windows", 501, 16, 16, arranqueConWindows());
    etiqueta(p, L"Copia de seguridad de los ajustes", 16, 56, 400);
    boton(p, L"Crear copia de seguridad", 504, 16, 84, 260);
    boton(p, L"Restaurar copia de seguridad", 505, 288, 84, 280);
  } else if (sec == 1 && sub == 0) {
    etiqueta(p, L"Micrófono", 16, 20, 300);
    hCfgMicro = comboConNombre(p, L"Micrófono", 404, 330, 16, 460);
    SendMessageW(hCfgMicro, CB_ADDSTRING, 0, (LPARAM)L"(el que elige Windows)");
    for (const auto& n : nombresMicrofonos()) SendMessageW(hCfgMicro, CB_ADDSTRING, 0, (LPARAM)n.c_str());
    int im = indiceMicroDeConfig();
    SendMessageW(hCfgMicro, CB_SETCURSEL, (WPARAM)(im < 0 ? 0 : im + 1), 0);
    boton(p, L"Aplicar", 404, 330, 56, 150);
  } else if (sec == 1 && sub == 1) {
    etiqueta(p, L"Salida de sonido", 16, 20, 300);
    hCfgSalida = comboConNombre(p, L"Salida de sonido", 403, 330, 16, 460);
    SendMessageW(hCfgSalida, CB_ADDSTRING, 0, (LPARAM)L"(el que elige Windows)");
    for (const auto& n : nombresSalidas()) SendMessageW(hCfgSalida, CB_ADDSTRING, 0, (LPARAM)n.c_str());
    int is = cfg.outDev[0].empty() ? -1 : buscarNombre(nombresSalidas(), olp::widen(cfg.outDev[0]));
    SendMessageW(hCfgSalida, CB_SETCURSEL, (WPARAM)(is < 0 ? 0 : is + 1), 0);
    boton(p, L"Aplicar", 403, 330, 56, 150);
  } else if (sec == 1 && sub == 2) {
    casilla(p, L"Bajar la música cuando alguien habla por el micrófono", 601, 16, 16, cfg.duckMic);
    casilla(p, L"Bajar la música mientras suena un jingle", 602, 16, 48, cfg.duckJingle);
    etiqueta(p, L"Nivel de la música con el atenuador activo, porcentaje", 16, 88, 460);
    hCfgDuckPct = campoTexto(p, L"Nivel de la música con el atenuador activo, porcentaje", 603, 490, 84, 120, std::to_wstring(cfg.duckPct));
    boton(p, L"Guardar", 604, 16, 124, 150);
  } else if (sec == 1 && sub == 4) {
    etiqueta(p, L"Calidad de la grabación en kilobits por segundo", 16, 20, 340);
    hCfgKbps = campoTexto(p, L"Calidad de la grabación en kilobits por segundo", 301, 370, 16, 120, std::to_wstring(cfg.recKbps));
    etiqueta(p, L"Carpeta donde se graba", 16, 60, 340);
    hCfgCarpeta = campoTexto(p, L"Carpeta donde se graba", 302, 370, 56, 420, olp::widen(cfg.recFolder));
    boton(p, L"Guardar", 402, 370, 100, 150);
  } else if (sec == 2 && sub == 0) {
    etiqueta(p, L"Servidor", 16, 16, 200);
    hCfgServidor = campoTexto(p, L"Servidor", 201, 220, 12, 560, olp::widen(cfg.stHost));
    etiqueta(p, L"Puerto", 16, 52, 200);
    hCfgPuerto = campoTexto(p, L"Puerto", 202, 220, 48, 120, std::to_wstring(cfg.stPort));
    etiqueta(p, L"Punto de montaje", 16, 88, 200);
    hCfgMonte = campoTexto(p, L"Punto de montaje", 203, 220, 84, 300, olp::widen(cfg.stMount));
    etiqueta(p, L"Usuario", 16, 124, 200);
    hCfgUsuario = campoTexto(p, L"Usuario", 204, 220, 120, 300, olp::widen(cfg.stUser));
    etiqueta(p, L"Contraseña", 16, 160, 200);
    hCfgClave = campoTexto(p, L"Contraseña", 205, 220, 156, 300, L"");
    boton(p, L"Guardar", 401, 220, 196, 150);
  } else {
    avisarPendiente(p, NOMBRE_SUB[sec][sub]);
  }
  subArmada[sec][sub] = true;
}

static void mostrarSub(int sec, int sub) {
  if (sec < 0 || sec >= NUM_SECCIONES || sub < 0 || sub >= 9) return;
  if (hSecTabs[sec]) mostrarPestana(hSecTabs[sec], sub);
}

// --- armado de una sección: se hace una sola vez, al elegirla ---
static void armarSeccion(int sec) {
  if (sec < 0 || sec >= NUM_SECCIONES || secArmada[sec]) return;
  HWND pag = hSecPag[sec];
  if (!pag) return;
  int n = cuantasSub(sec);
  if (n == 0) {
    avisarPendiente(pag, NOMBRE_SECCION[sec]);
    secArmada[sec] = true;
    return;
  }
  // La página se mide y se coloca ANTES de crear sus controles: si no, nacerían del tamaño
  // mínimo que tiene una pestaña recién creada y el contenido no se vería.
  RECT r = { 0, 0, 0, 0 };
  GetClientRect(hCfgTabs, &r);
  SendMessageW(hCfgTabs, TCM_ADJUSTRECT, FALSE, (LPARAM)&r);
  SetWindowPos(pag, nullptr, r.left, r.top, r.right - r.left, r.bottom - r.top, SWP_NOZORDER);
  RECT rp;
  GetClientRect(pag, &rp);
  hSecTabs[sec] = subPestanas(pag, NOMBRE_SECCION[sec], 8, 8, rp.right - 16, rp.bottom - 16);
  for (int j = 0; j < n; j++) hSubPag[sec][j] = agregarPestana(hSecTabs[sec], NOMBRE_SUB[sec][j]);
  mostrarPestana(hSecTabs[sec], 0);
  secArmada[sec] = true;
  armarSub(sec, 0);
}

static void elegirSeccion(int sec) {
  if (sec < 0 || sec >= NUM_SECCIONES) return;
  seccionElegida = sec;
  armarSeccion(sec);
  mostrarPestana(hCfgTabs, sec);
  decir(std::wstring(L"Sección ") + NOMBRE_SECCION[sec] + L".");
}

// --- guardados ---
static void guardarRed() {
  wchar_t t[512];
  if (hCfgServidor) { GetWindowTextW(hCfgServidor, t, 512); cfg.stHost = a8(t); }
  if (hCfgPuerto) { GetWindowTextW(hCfgPuerto, t, 512); cfg.stPort = _wtoi(t); }
  if (hCfgMonte) { GetWindowTextW(hCfgMonte, t, 512); cfg.stMount = a8(t); }
  if (hCfgUsuario) { GetWindowTextW(hCfgUsuario, t, 512); cfg.stUser = a8(t); }
  if (hCfgClave) { GetWindowTextW(hCfgClave, t, 512); if (t[0]) cfg.ponerStPass(a8(t)); }
  guardarAjustesCpp();
}
static void guardarGrabacion() {
  wchar_t t[512];
  if (hCfgKbps) { GetWindowTextW(hCfgKbps, t, 512); cfg.recKbps = _wtoi(t); }
  if (hCfgCarpeta) { GetWindowTextW(hCfgCarpeta, t, 512); cfg.recFolder = a8(t); }
  guardarAjustesCpp();
}
static void guardarDucking() {
  cfg.duckMic = SendMessageW(GetDlgItem(hCfg, 601), BM_GETCHECK, 0, 0) == BST_CHECKED;
  cfg.duckJingle = SendMessageW(GetDlgItem(hCfg, 602), BM_GETCHECK, 0, 0) == BST_CHECKED;
  wchar_t t[64] = L"";
  if (hCfgDuckPct) GetWindowTextW(hCfgDuckPct, t, 64);
  int v = _wtoi(t); if (v < 0) v = 0; if (v > 100) v = 100;
  cfg.duckPct = v;
  guardarAjustesCpp();
}
static void cambiarSalidaElegida() {
  int i = (int)SendMessageW(hCfgSalida, CB_GETCURSEL, 0, 0);
  std::string disp = i <= 0 ? "default" : std::to_string(i - 1);
  std::string error;
  if (motor.cambiarSalida(disp, error)) {
    cfg.outDev[0] = i <= 0 ? "" : a8(nombresSalidas()[i - 1]);
    guardarAjustesCpp();
    decir(L"Salida de sonido cambiada.");
  } else {
    decir(L"No se pudo cambiar la salida: " + olp::widen(error));
  }
}
static void cambiarMicroElegido() {
  int i = (int)SendMessageW(hCfgMicro, CB_GETCURSEL, 0, 0);
  std::string error;
  motor.cambiarMicrofono(i <= 0 ? -1 : i - 1, error);
  cfg.micDev[0] = i <= 0 ? "" : a8(nombresMicrofonos()[i - 1]);
  guardarAjustesCpp();
  decir(error.empty() ? L"Micrófono cambiado." : L"No se pudo cambiar el micrófono: " + olp::widen(error));
}
static void ayudaDeSeccion() {
  MessageBoxW(hCfg, AYUDA_SECCION[seccionElegida], NOMBRE_SECCION[seccionElegida], MB_OK | MB_ICONINFORMATION);
}

static LRESULT CALLBACK procConfig(HWND h, UINT m, WPARAM w, LPARAM l) {
  switch (m) {
    case WM_NOTIFY: {
      LPNMHDR nh = (LPNMHDR)l;
      if (nh->code == TCN_SELCHANGE) {
        if (nh->hwndFrom == hCfgTabs) {
          elegirSeccion((int)SendMessageW(hCfgTabs, TCM_GETCURSEL, 0, 0));
          return 0;
        }
        for (int s = 0; s < NUM_SECCIONES; s++) {
          if (hSecTabs[s] && nh->hwndFrom == hSecTabs[s]) {
            int j = (int)SendMessageW(hSecTabs[s], TCM_GETCURSEL, 0, 0);
            armarSub(s, j);          // se arma al elegirla, no antes
            mostrarSub(s, j);
            return 0;
          }
        }
      }
      return 0;
    }
    case WM_COMMAND:
      switch (LOWORD(w)) {
        case 401: guardarRed(); decir(L"Datos del servidor guardados."); return 0;
        case 402: guardarGrabacion(); decir(L"Datos de grabación guardados."); return 0;
        case 403: cambiarSalidaElegida(); return 0;
        case 404: cambiarMicroElegido(); return 0;
        case 501: {
          bool activo = IsDlgButtonChecked(h, 501) == BST_CHECKED;
          ponerArranqueConWindows(activo);
          decir(activo ? L"El programa se abre solo al encender Windows." : L"El programa ya no se abre solo al encender Windows.");
          return 0;
        }
        case 504: crearCopiaSeguridad(); return 0;
        case 505: restaurarCopiaSeguridad(); return 0;
        case 604: guardarDucking(); decir(L"Atenuación por voz guardada."); return 0;
        case 701: ayudaDeSeccion(); return 0;
        case IDCANCEL: DestroyWindow(h); return 0;
      }
      return 0;
    case WM_SIZE: {
      if (!hCfgTabs) return 0;
      RECT rc;
      GetClientRect(h, &rc);
      SetWindowPos(hCfgTabs, nullptr, 8, 8, rc.right - 16, rc.bottom - 70, SWP_NOZORDER);
      SetWindowPos(GetDlgItem(h, 701), nullptr, 8, rc.bottom - 52, 260, 32, SWP_NOZORDER);
      if (seccionElegida >= 0 && seccionElegida < NUM_SECCIONES && hSecTabs[seccionElegida]) {
        RECT r2 = { 0, 0, 0, 0 };
        GetClientRect(hCfgTabs, &r2);
        SendMessageW(hCfgTabs, TCM_ADJUSTRECT, FALSE, (LPARAM)&r2);
        HWND pg = hSecPag[seccionElegida];
        SetWindowPos(pg, nullptr, r2.left, r2.top, r2.right - r2.left, r2.bottom - r2.top, SWP_NOZORDER);
        SetWindowPos(hSecTabs[seccionElegida], nullptr, 8, 8, (r2.right - r2.left) - 16, (r2.bottom - r2.top) - 16, SWP_NOZORDER);
        mostrarPestana(hSecTabs[seccionElegida], (int)SendMessageW(hSecTabs[seccionElegida], TCM_GETCURSEL, 0, 0));
      }
      return 0;
    }
    case WM_KEYDOWN:
      if (w == VK_F1) { ayudaDeSeccion(); return 0; }
      return 0;
    case WM_CLOSE:
      DestroyWindow(h);
      return 0;
    case WM_DESTROY:
      for (int s = 0; s < NUM_SECCIONES; s++) { secArmada[s] = false; hSecTabs[s] = nullptr; hSecPag[s] = nullptr; for (int j = 0; j < 9; j++) { subArmada[s][j] = false; hSubPag[s][j] = nullptr; } }
      hCfg = nullptr;
      return 0;
  }
  return DefWindowProcW(h, m, w, l);
}

// La Configuración vive en wxWidgets (config_wx.cpp) y trabaja sobre la misma configuración que
// usa el motor. Lo que se acepta ahí se guarda en ajustes-cpp.json.
olp::Config abrirConfiguracionWx(void* hwndPadre, olp::Config actual,
                                 std::function<std::vector<olp::InfoEncoder>()> estados,
                                 std::function<bool(const std::string&, std::string&)> conectarRetrans,
                                 std::function<void()> desconectarRetrans,
                                 std::function<std::string()> estadoRetrans,
                                 std::function<bool(const olp::Config&)> guardarAhora = {},
                                 int secIni = 0, int subIni = 0);
void mostrarManualWx(void* hwndPadre, const std::wstring& seccion);
void mostrarCambiosWx(void* hwndPadre);

// Servidor directo: publica el aire para que los receptores se conecten a la radio.
static olpb::EmisorDirecto emisorDirecto;
static int avisosDirecto = 0;

static std::vector<int> bitratesDeTexto(const std::string& texto) {
  std::vector<int> lista;
  int valor = 0;
  bool hay = false;
  for (char c : texto) {
    if (c >= '0' && c <= '9') { valor = valor * 10 + (c - '0'); hay = true; }
    else if (hay) { if (valor >= 32 && valor <= 320) lista.push_back(valor); valor = 0; hay = false; }
  }
  if (hay && valor >= 32 && valor <= 320) lista.push_back(valor);
  return lista;
}

static void aplicarDirecto() {
  emisorDirecto.detener();
  motor.copiarAire(false);
  if (!cfg.directoUsar) return;
  olpb::EmisorDirectoCfg dcfg;
  dcfg.usar = true;
  dcfg.puerto = cfg.directoPuerto;
  dcfg.usuario = cfg.directoUsuario;
  dcfg.clave = cfg.directoClave();
  dcfg.bitrates = bitratesDeTexto(cfg.directoBitrates);
  dcfg.certRuta = cfg.directoCert;
  dcfg.claveRuta = cfg.directoCertClave;
  std::string error;
  avisosDirecto = 0;
  bool bien = emisorDirecto.iniciar(
      dcfg, [](float* destino, int fotogramas) { return motor.sacarAire(destino, fotogramas); },
      [](const std::string& t) {
        if (avisosDirecto++ < 2) decir(olp::widen(t));
      },
      error);
  if (!bien) {
    decir(L"El servidor directo no arrancó: " + olp::widen(error));
    return;
  }
  motor.copiarAire(true);
}

// Puente para salir de CGNAT: nuestro, sin depender de nadie. Si está encendido en la
// Configuración, la estación mantiene abierta la conexión de salida y el programa la cuida sola.
static olp::Puente puente;
static int avisosPuente = 0;

static void aplicarPuente() {
  puente.detener();
  if (!cfg.puenteUsar) return;
  olp::PuenteCfg pc;
  pc.usar = true;
  pc.servidor = cfg.puenteServidor;
  pc.puerto = cfg.puentePuerto;
  pc.estacion = cfg.puenteEstacion;
  pc.clave = cfg.puenteClave();
  pc.destino = cfg.puenteDestino;
  if (pc.servidor.empty() || pc.estacion.empty() || pc.clave.empty()) {
    decir(L"El puente está encendido, pero faltan datos en Configuración, Red, Puente.");
    return;
  }
  avisosPuente = 0;
  puente.iniciar(pc, [](const std::string& t) {
    // Habla sólo lo que importa y sólo las dos primeras veces, para no tapar el aire.
    bool importa = t.find("conectado al servidor") != std::string::npos ||
                   t.find("no aceptó") != std::string::npos ||
                   t.find("faltan") != std::string::npos ||
                   t.find("no se pudo") != std::string::npos;
    if (importa && avisosPuente < 2) {
      avisosPuente++;
      size_t dos = t.find(": ");
      decir(olp::widen(dos == std::string::npos ? t : t.substr(dos + 2)));
    }
  });
}

static void abrirConfiguracion(int secIni = 0, int subIni = 0) {
  olp::anotar("interfaz: abrir Configuración");
  {
    // Resumen de lo que hay guardado, para que el registro diga con qué datos se abrió la ventana
    // si algo falla en la máquina de alguien.
    char resumen[400];
    std::snprintf(resumen, sizeof(resumen),
                  "configuración: datos guardados: principal %d, auxiliar %d, pisadores %d, fuentes %d, "
                  "tonos %d, intros %d, retransmisiones %d, encoders %d",
                  (int)cfg.mainList.size(), (int)cfg.auxList.size(), (int)cfg.pisadores.size(),
                  (int)cfg.fuentes.size(), (int)cfg.tonos.size(), (int)cfg.intros.size(),
                  (int)cfg.retransmisiones.size(), (int)cfg.encoders.size());
    olp::anotar(resumen);
  }
  olp::pasoInterfaz("configuración: preparando la ventana");
  // Mientras la Configuración está abierta no corre el temporizador de la ventana principal: sus
  // avisos y sus consultas al motor no tienen por qué meterse en el bucle del diálogo.
  if (hMain) KillTimer(hMain, 1);
  decir(L"Configuración abierta.");
  olp::Config antes = cfg;
  auto guardarAhora = [](const olp::Config& c) -> bool {
    cfg = c;
    cfg.saveComo(cfg.dir() + "\\ajustes-cpp.json");
    std::ifstream comprobar(olp::widen(cfg.dir() + "\\ajustes-cpp.json").c_str());
    if (!comprobar.good()) { olp::anotar("configuración: no se pudo escribir ajustes-cpp.json"); return false; }
    olp::anotar("configuración: ajustes guardados desde el cuadro de retransmisión");
    return true;
  };
  olp::Config despues;
  // Con Configuración abierta corre el bucle de wxWidgets, no el nuestro: los atajos de aviso se
  // registran como teclas del hilo mientras el cuadro está abierto, y se sueltan al cerrar.
  const int ID_AVISO_RETRANS = 0x4F01, ID_AVISO_EVENTOS = 0x4F02;
  bool hotRetrans = false, hotEventos = false;
  if (hMain) {
    hotRetrans = RegisterHotKey(hMain, ID_AVISO_RETRANS, MOD_ALT | MOD_SHIFT | MOD_NOREPEAT, 'P') != 0;
    hotEventos = RegisterHotKey(hMain, ID_AVISO_EVENTOS, MOD_CONTROL | MOD_SHIFT | MOD_NOREPEAT, 'P') != 0;
    if (!hotRetrans) olp::anotar("atajo: no se pudo tomar Alt+Shift+P con Configuración abierta");
    if (!hotEventos) olp::anotar("atajo: no se pudo tomar Control+Shift+P con Configuración abierta");
  }
  struct SueltaAvisos {
    HWND h; int a; int b; bool sa; bool sb;
    ~SueltaAvisos() { if (h) { if (sa) UnregisterHotKey(h, a); if (sb) UnregisterHotKey(h, b); } }
  } suelta{hMain, ID_AVISO_RETRANS, ID_AVISO_EVENTOS, hotRetrans, hotEventos};
  try {
  despues = abrirConfiguracionWx(hMain, antes,
      []() {
        std::vector<olp::InfoEncoder> lista = motor.estadoEncoders();
        olpb::Estado e = motor.estado();
        olp::InfoEncoder integrado;
        integrado.id = "integrado";
        integrado.nombre = "Servidor integrado";
        integrado.estado = e.integrada ? olp::EstadoEncoder::Emitiendo : olp::EstadoEncoder::Desconectado;
        lista.insert(lista.begin(), integrado);
        return lista;
      },
      [](const std::string& url, std::string& error) { return motor.conectarRetransmision(url, error); },
      []() { motor.desconectarRetransmision(); },
      []() {
        const std::string e = motor.estadoRetransmision();
        const std::string t = motor.tituloRetransmision();
        return t.empty() ? e : (e + " - " + t);
      },
      guardarAhora, secIni, subIni);
  } catch (const std::exception& e) {
    olp::anotar(std::string("configuración: falló al abrir: ") + e.what());
    decir(L"No se pudo abrir Configuración. El motivo quedó anotado en el registro de arranque.");
    if (hMain) SetTimer(hMain, 1, 1000, nullptr);
    return;
  } catch (...) {
    olp::anotar("configuración: falló al abrir sin explicación");
    decir(L"No se pudo abrir Configuración. El motivo quedó anotado en el registro de arranque.");
    if (hMain) SetTimer(hMain, 1, 1000, nullptr);
    return;
  }
  cfg = despues;
  guardarAjustesCpp();
  motor.efectosMicrofono(cfg.efectosMic);
  motor.locucionesHorarias(cfg.hourSpeech, cfg.halfHour, cfg.hourFolder, cfg.hourVolume);
  motor.parrilla(cfg.parrilla, cfg.parrillaVolumen);
  SetForegroundWindow(hMain);
  // El foco vuelve a la lista Principal: devolverlo al marco deja al lector sin nada que anunciar.
  if (hLista[bandaActual]) SetFocus(hLista[bandaActual]); else SetFocus(hMain);
  aplicarPuente();
  aplicarDirecto();
  olp::anotar("interfaz: Configuración cerrada");
  olp::pasoInterfaz("interfaz: volviendo de Configuración");
  if (hMain) SetTimer(hMain, 1, 500, nullptr);
  decir(L"Configuración cerrada.");
}
// ---------- ventana principal ----------
static void refrescarLista(int banda) {
  SendMessageW(hLista[banda], LB_RESETCONTENT, 0, 0);
  for (const auto& p : motor.lista(banda)) {
    size_t barra = p.find_last_of("/\\");
    std::wstring nombre = olp::widen(barra == std::string::npos ? p : p.substr(barra + 1));
    SendMessageW(hLista[banda], LB_ADDSTRING, 0, (LPARAM)nombre.c_str());
  }
}

static void agregarArchivos(int banda) {
  std::vector<wchar_t> buffer(65536, 0);
  OPENFILENAMEW of = {};
  of.lStructSize = sizeof(of);
  of.hwndOwner = hMain;
  of.lpstrFilter = L"Audio (*.mp3;*.wav;*.ogg)\0*.mp3;*.wav;*.ogg\0Todos\0*.*\0";
  of.lpstrFile = buffer.data();
  of.nMaxFile = 65535;
  of.Flags = OFN_ALLOWMULTISELECT | OFN_EXPLORER | OFN_FILEMUSTEXIST;
  if (!GetOpenFileNameW(&of)) return;
  std::vector<std::string> nuevas = motor.lista(banda);
  std::wstring carpeta = buffer.data();
  wchar_t* p = buffer.data() + carpeta.size() + 1;
  int agregadas = 0;
  if (*p == 0) {
    nuevas.push_back(a8(carpeta));
    agregadas = 1;
  } else {
    while (*p) {
      std::wstring nombre = p;
      nuevas.push_back(a8(carpeta + L"\\" + nombre));
      p += nombre.size() + 1;
      agregadas++;
    }
  }
  motor.ponerLista(banda, nuevas);
  if (banda == 0) cfg.mainList = nuevas; else cfg.auxList = nuevas;
  cfg.saveComo(cfg.dir() + "\\ajustes-cpp.json");
  refrescarLista(banda);
  decir(L"Se agregaron " + std::to_wstring(agregadas) + L" pistas. La lista tiene " + std::to_wstring(nuevas.size()) + L".");
}

static void exportarLista() {
  std::vector<std::string> pistas = motor.lista(bandaActual);
  if (pistas.empty()) { decir(L"La lista está vacía."); return; }
  std::vector<wchar_t> buffer(MAX_PATH, 0);
  wcscpy_s(buffer.data(), MAX_PATH, bandaActual == 0 ? L"Lista principal.m3u" : L"Lista auxiliar.m3u");
  OPENFILENAMEW of = {};
  of.lStructSize = sizeof(of);
  of.hwndOwner = hMain;
  of.lpstrFilter = L"Lista (*.m3u)\0*.m3u\0Todos\0*.*\0";
  of.lpstrFile = buffer.data();
  of.nMaxFile = MAX_PATH;
  of.lpstrDefExt = L"m3u";
  of.Flags = OFN_OVERWRITEPROMPT | OFN_EXPLORER;
  if (!GetSaveFileNameW(&of)) return;
  FILE* f = nullptr;
  if (_wfopen_s(&f, buffer.data(), L"wb") != 0 || !f) { decir(L"No se pudo escribir la lista."); return; }
  fputs("#EXTM3U\r\n", f);
  for (const auto& p : pistas) fputs((p + "\r\n").c_str(), f);
  fclose(f);
  decir(L"Lista exportada con " + std::to_wstring(pistas.size()) + L" pistas.");
}

static void grabar(bool empezar) {
  if (empezar) {
    SYSTEMTIME st;
    GetLocalTime(&st);
    wchar_t nombre[80];
    swprintf_s(nombre, L"%04d%02d%02d-%02d%02d.mp3", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute);
    std::wstring ruta = olp::widen(cfg.recFolder) + L"\\" + nombre;
    std::string error;
    if (motor.grabar(a8(ruta), cfg.recKbps > 0 ? cfg.recKbps : 192, error)) {
      SetWindowTextW(hGrabar, L"Detener grabación");
      decir(L"Grabando en " + ruta);
    } else {
      decir(L"No se pudo grabar: " + olp::widen(error));
    }
  } else {
    motor.detenerGrabacion();
    SetWindowTextW(hGrabar, L"Grabar");
    decir(L"Grabación terminada.");
  }
}

static void conectar() {
  // La lista de Encoders es la de él: cada renglón es un encoder y se conectan todos a la vez.
  // Los del servidor integrado emiten desde esta máquina; los demás, a su servidor de afuera.
  if (cfg.encoders.empty()) { decir(L"Primero carga un encoder en Configuración, Red, Encoders."); return; }
  std::string error;
  std::vector<olp::EncoderCfg> remotos;
  bool alguno = false;
  for (const auto& c : cfg.encoders) {
    if (c.tipo != "Servidor integrado") { remotos.push_back(c); continue; }
    if (motor.emitirIntegrado(c.monte, c.nombre, c.genero, c.kbps, c.puerto, c.max,
                              c.exigirAuth, "", error)) {
      alguno = true;
    } else {
      decir(L"No se pudo emitir: " + olp::widen(error));
      return;
    }
  }
  if (!remotos.empty()) {
    if (motor.emitirLista(remotos, true, error)) alguno = true;
    else { decir(L"No se pudo emitir: " + olp::widen(error)); return; }
  }
  if (!alguno) { decir(L"No se pudo emitir."); return; }
  SetWindowTextW(hEmitir, L"Desconectar");
  decir(cfg.encoders.size() == 1 ? L"Emitiendo a 1 servidor."
       : L"Emitiendo a " + std::to_wstring(cfg.encoders.size()) + L" servidores a la vez.");
}
static void desconectar() {
  motor.cortarEmision();
  SetWindowTextW(hEmitir, L"Conectar");
  decir(L"Emisión desconectada.");
}

// Desplazamiento de la ventana: si el contenido no entra en la pantalla, se corre hacia arriba y
// hacia abajo, y ningún control queda fuera del borde.
static const int ALTO_CONTENIDO_MAXIMO = 880;
static int desplazamiento = 0;

// El alto del contenido se mide sobre los controles que hay de verdad: si mañana se agrega una fila,
// el desplazamiento la alcanza sin que nadie se acuerde de tocar una constante.
static int altoDelContenido(HWND h) {
  int alto = 0;
  for (HWND c = GetWindow(h, GW_CHILD); c; c = GetWindow(c, GW_HWNDNEXT)) {
    RECT r;
    if (!GetWindowRect(c, &r)) continue;
    MapWindowPoints(nullptr, h, (POINT*)&r, 2);
    if (r.bottom > alto) alto = r.bottom;
  }
  return alto > 0 ? alto + 10 : ALTO_CONTENIDO_MAXIMO;
}

static void ajustarBarraDeDesplazamiento(HWND h) {
  RECT c;
  GetClientRect(h, &c);
  SCROLLINFO si = {sizeof si};
  si.fMask = SIF_RANGE | SIF_PAGE | SIF_POS;
  si.nMin = 0;
  si.nMax = altoDelContenido(h) - 1;
  si.nPage = (UINT)c.bottom;
  si.nPos = desplazamiento;
  SetScrollInfo(h, SB_VERT, &si, TRUE);
}

static void desplazarA(HWND h, int nuevo) {
  RECT c;
  GetClientRect(h, &c);
  const int maximo = altoDelContenido(h) - (int)c.bottom;
  if (nuevo < 0) nuevo = 0;
  if (nuevo > maximo) nuevo = maximo < 0 ? 0 : maximo;
  const int dy = desplazamiento - nuevo;
  desplazamiento = nuevo;
  if (dy)
    ScrollWindowEx(h, 0, dy, nullptr, nullptr, nullptr, nullptr,
                   SW_SCROLLCHILDREN | SW_INVALIDATE | SW_ERASE);
  ajustarBarraDeDesplazamiento(h);
  UpdateWindow(h);
}

// Deja a la vista el control que acaba de tomar el foco.
static void asegurarVisible(HWND h, HWND control) {
  if (!h || !control) return;
  RECT r;
  GetWindowRect(control, &r);
  MapWindowPoints(nullptr, h, (POINT*)&r, 2);
  RECT c;
  GetClientRect(h, &c);
  if (r.bottom > c.bottom) desplazarA(h, desplazamiento + (r.bottom - c.bottom) + 8);
  else if (r.top < 0) desplazarA(h, desplazamiento + r.top - 8);
}

// Enter y P reproducen, S detiene, N siguiente, M micrófono, F11 dice qué suena,
// Control+1 y Control+2 van a cada lista, Control+T emisión, Control+R grabación,
// Control+A agregar archivos, Control+O configuración, Control+K pisadores
// y Control con las flechas para el volumen general.
// Los dos avisos de estado, en un solo lugar: los usan el atajo de la ventana principal, el atajo
// mientras Configuración está abierta y la tecla global que se registra en ese momento.
static void anunciarRetransmision() {
  olp::anotar("atajo: Alt+Shift+P, diciendo la retransmisión");
  const std::string estado = motor.estadoRetransmision();
  const std::string titulo = motor.tituloRetransmision();
  if (estado.empty()) {
    decir(L"No hay ninguna retransmisión en curso.");
  } else {
    std::wstring t = L"Retransmisión: " + olp::widen(estado);
    if (!titulo.empty()) t += L". Está sonando: " + olp::widen(titulo);
    decir(t);
  }
}

static void anunciarEventos() {
  olp::anotar("atajo: Control+Shift+P, diciendo si hay eventos");
  decir(L"No hay otros eventos: el planificador de eventos todavía no está en esta versión.");
}

static bool atajoAviso(const MSG& msg) {
  if (msg.message != WM_KEYDOWN && msg.message != WM_SYSKEYDOWN) return false;
  if (msg.wParam != 'P') return false;
  if ((GetKeyState(VK_SHIFT) & 0x8000) == 0) return false;
  const bool control = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
  const bool alt = (GetKeyState(VK_MENU) & 0x8000) != 0;
  if (!control && !alt) return false;
  if (control) anunciarEventos(); else anunciarRetransmision();
  return true;
}

static void menuAcercaDe();
static void menuContactar();

static bool atajo(const MSG& msg) {
  // Alt+Shift+P llega como WM_SYSKEYDOWN (porque Alt está apretado), no como WM_KEYDOWN. Antes se
  // descartaba ahí y por eso el atajo se quedaba callado con la ventana principal adelante.
  if (msg.message != WM_KEYDOWN && msg.message != WM_SYSKEYDOWN) return false;
  olp::pasoInterfaz("interfaz: atendiendo una tecla");
  bool control = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
  {
    // Queda anotado qué tecla se apretó: si algo se cae, se sabe dónde estaba parada.
    wchar_t tecla[64] = L"";
    if (msg.wParam >= 32 && msg.wParam < 127)
      swprintf_s(tecla, L"%s%c", control ? L"Control+" : L"", (wchar_t)msg.wParam);
    else if (msg.wParam == VK_F12) wcscpy_s(tecla, L"F12");
    else if (msg.wParam == VK_F11) wcscpy_s(tecla, L"F11");
    else if (msg.wParam == VK_RETURN) wcscpy_s(tecla, L"Enter");
    else if (msg.wParam == VK_TAB) wcscpy_s(tecla, control ? L"Control+Tab" : L"Tab");
    if (tecla[0]) olp::anotar(std::wstring(L"interfaz: tecla ") + tecla);
  }
  switch (msg.wParam) {
    // Volumen general con Control y las flechas: arriba o derecha sube, abajo o izquierda baja.
    case VK_LEFT: case VK_RIGHT: case VK_UP: case VK_DOWN: {
      if (!control) return false;
      const int paso = (msg.wParam == VK_RIGHT || msg.wParam == VK_UP) ? 5 : -5;
      int nuevo = (int)SendMessageW(hVolGen, TBM_GETPOS, 0, 0) + paso;
      if (nuevo < 0) nuevo = 0;
      if (nuevo > 100) nuevo = 100;
      SendMessageW(hVolGen, TBM_SETPOS, TRUE, nuevo);
      motor.volumenGeneral(nuevo);
      guardarAjustes();
      decir(L"Volumen general " + std::to_wstring(nuevo) + L" por ciento");
      return true;
    }
    case VK_RETURN: motor.reproducir(bandaActual, (int)SendMessageW(hLista[bandaActual], LB_GETCURSEL, 0, 0)); return true;
    case 'N': motor.siguiente(bandaActual); return true;
    case 'M': {
      bool abierto = !motor.estado().microfono;
      SendMessageW(hMicro, BM_SETCHECK, abierto ? BST_CHECKED : BST_UNCHECKED, 0);
      motor.microfono(abierto);
      decir(abierto ? L"Micrófono 1 al aire." : L"Micrófono 1 cerrado.");
      return true;
    }
    case VK_F11: {
      olpb::Estado e = motor.estado();
      decir(e.reproduciendo ? L"Suena " + olp::widen(e.pista) : std::wstring(L"No hay nada sonando."));
      return true;
    }
    case '1': if (control) { bandaActual = 0; SetFocus(hLista[0]); decir(L"Principal."); return true; } return false;
    case '2': if (control) { bandaActual = 1; SetFocus(hLista[1]); decir(L"Auxiliar."); return true; } return false;
    case 'T': if (control) { if (motor.estado().emitiendo) desconectar(); else conectar(); return true; } return false;
    case 'R': if (control) { grabar(!motor.estado().grabando); return true; } return false;
    case 'A':
      if (control) {
        // Control+A es Principal y Control+Mayús+A es Auxiliar: cada lista tiene su atajo propio.
        const bool mayus = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
        const int banda = mayus ? 1 : 0;
        bandaActual = banda;
        agregarArchivos(banda);
        return true;
      }
      return false;
    case 'P': {
      // Alt+Shift+P dice siempre algo de la retransmisión: cuál está en curso y qué suena, o que
      // no hay ninguna. Anda con la ventana principal enfocada, sin abrir Configuración.
      // Control+Shift+P: los demás eventos. Hoy el planificador todavía no está en el C++, así que
      // avisa eso mismo, con todas las letras, en vez de quedarse callado.
      if ((GetKeyState(VK_SHIFT) & 0x8000) && control) { anunciarEventos(); return true; }
      if ((GetKeyState(VK_SHIFT) & 0x8000) && (GetKeyState(VK_MENU) & 0x8000)) { anunciarRetransmision(); return true; }
      // P reproduce la lista donde está parado; Control+P reproduce Auxiliar desde cualquier lado.
      const int banda = control ? 1 : bandaActual;
      bandaActual = banda;
      motor.reproducir(banda, (int)SendMessageW(hLista[banda], LB_GETCURSEL, 0, 0));
      return true;
    }
    case 'S': {
      // S detiene la lista donde está parado; Control+S detiene Auxiliar desde cualquier lado.
      const int banda = control ? 1 : bandaActual;
      bandaActual = banda;
      motor.detenerPista(banda);
      decir(banda == 0 ? L"Principal detenido." : L"Auxiliar detenido.");
      return true;
    }
    // Los atajos que Ana usa en la versión que está al aire se respetan en su sitio: los que
    // abren ventanas que todavía no están avisan que están pendientes, y no se les da otro uso.
    case 'L':
      if (control) {
        motor.reiniciarPicos();
        saturacionAvisada = false;
        decir(L"Picos restablecidos.");
        return true;
      }
      return false;
    case 'K': if (control) { abrirPisadores(); return true; } return false;
    case VK_PRIOR: if (hMain) { desplazarA(hMain, desplazamiento - 200); } return true;
    case VK_NEXT: if (hMain) { desplazarA(hMain, desplazamiento + 200); } return true;
    case VK_F1: mostrarManualWx(hMain, L""); return true;
    case VK_F12: decir(L"Compilación del " + compilacion() + L"."); return true;
    // Configuración: con O sola o con Control+O, con el foco donde sea. Ana la usa así en la
    // versión que está al aire, y sin ella no se puede cargar nada.
    case 'O':
      if (control) { abrirConfiguracion(1, 5); return true; }   // Audio > Encoders, como el ítem del menú
      abrirConfiguracion();
      return true;
    case 'H': if (control) { mostrarCambiosWx(hMain); return true; } return false;
    case 'E': if (control) { menuContactar(); return true; } return false;
    case VK_F2: menuAcercaDe(); return true;
  }
  return false;
}

// Deja el recorrido con Tab sólo en las dos listas: a todos los demás controles de la ventana
// principal les saca el estilo de tabulación (siguen visibles y con su función, y se usan con el
// mouse o con los atajos). Después recorre el árbol y anota en el registro qué quedó, para poder
// afirmar cómo se comprobó y no suponerlo.
static void dejarSoloLasListasEnElRecorrido(HWND raiz) {
  struct Datos {
    HWND permitidos[2];
    int quitados;
  } datos = {{hLista[0], hLista[1]}, 0};
  EnumChildWindows(
      raiz,
      [](HWND hijo, LPARAM lp) -> BOOL {
        Datos* d = (Datos*)lp;
        const bool esLista = hijo == d->permitidos[0] || hijo == d->permitidos[1];
        const LONG estilo = GetWindowLongW(hijo, GWL_STYLE);
        if (!esLista && (estilo & WS_TABSTOP)) {
          SetWindowLongW(hijo, GWL_STYLE, estilo & ~WS_TABSTOP);
          d->quitados++;
        }
        return TRUE;
      },
      (LPARAM)&datos);
  // Comprobación: se vuelve a recorrer y se anota qué controles quedaron en el recorrido.
  struct Cuenta {
    HWND permitidos[2];
    int enElRecorrido;
    int total;
    std::wstring detalle;
  } cuenta = {{hLista[0], hLista[1]}, 0, 0, L""};
  EnumChildWindows(
      raiz,
      [](HWND hijo, LPARAM lp) -> BOOL {
        Cuenta* c = (Cuenta*)lp;
        c->total++;
        if (GetWindowLongW(hijo, GWL_STYLE) & WS_TABSTOP) {
          c->enElRecorrido++;
          wchar_t texto[80] = L"";
          GetWindowTextW(hijo, texto, 80);
          c->detalle += L" [" + std::wstring(texto) + L"]";
        }
        return TRUE;
      },
      (LPARAM)&cuenta);
  wchar_t linea[400];
  swprintf_s(linea, L"recorrido: %d controles, %d en el recorrido con Tab:%s (se le sacó el estilo a %d)",
             cuenta.total, cuenta.enElRecorrido, cuenta.detalle.c_str(), datos.quitados);
  olp::anotar(linea);
}

// ---------- ítems de la barra de menú ----------
static void menuAcercaDe() {
  std::wstring texto = L"Ol Producciones Broadcaster, versión C++.\n";
  texto += L"\nUn programa de Ol Producciones.\nTodos los derechos reservados.";
  decir(L"Ol Producciones Broadcaster, versión C++.");
  MessageBoxW(hMain, texto.c_str(), L"Acerca de Ol Producciones Broadcaster", MB_OK | MB_ICONINFORMATION);
}

static void menuBuscarActualizaciones() {
  decir(L"Buscando actualizaciones.");
  std::string version, error;
  if (!olp::consultarCanal(URL_VERSION, VERSION, version, error)) {
    olp::anotar("menú: no se pudo comprobar si hay actualizaciones: " + error);
    decir(L"No se pudo comprobar si hay actualizaciones. Revisá tu internet e intentá de nuevo.");
    return;
  }
  if (version.empty()) {
    decir(std::wstring(L"Ya tenés la última versión, ") + olp::widen(VERSION) + L".");
  } else {
    decir(L"Hay una versión nueva, " + olp::widen(version) + L". El programa la descarga sola cuando lo abras.");
  }
}

static DWORD WINAPI hiloContactar(LPVOID) {
  // Dirección de contacto de Ol Producciones.
  ShellExecuteW(nullptr, L"open", L"mailto:contacto@olproducciones.com?subject=Ol%20Producciones%20Broadcaster",
                nullptr, nullptr, SW_SHOWNORMAL);
  return 0;
}

static void menuContactar() {
  // El correo se abre en un hilo aparte: si la máquina no tiene cliente de correo configurado,
  // Windows se queda esperando y el programa no puede quedar trabado por abrir un correo.
  if (HANDLE t = CreateThread(nullptr, 0, hiloContactar, nullptr, 0, nullptr)) CloseHandle(t);
  decir(L"Se abrió el correo para escribir a Ol Producciones.");
}

static LRESULT CALLBACK proc(HWND h, UINT m, WPARAM w, LPARAM l) {
  switch (m) {

    case WM_HOTKEY:
      if (w == 0x4F01) { anunciarRetransmision(); return 0; }
      if (w == 0x4F02) { anunciarEventos(); return 0; }
      return 0;
    case WM_CREATE: {
      // Barra de menú con la estructura del programa de referencia: Lista, Configuración,
      // Herramientas y Ayuda. Solo ítems que hacen algo; nada vacío ni pendiente.
      {
        HMENU barraM = CreateMenu();
        HMENU mLista = CreatePopupMenu();
        AppendMenuW(mLista, MF_STRING, 2001, L"Cerrar el programa\tAlt+F4");
        AppendMenuW(barraM, MF_POPUP, (UINT_PTR)mLista, L"&Lista");
        HMENU mConf = CreatePopupMenu();
        AppendMenuW(mConf, MF_STRING, 2002, L"Ajustes de audio, dispositivos y encoders...\tCtrl+O");
        AppendMenuW(barraM, MF_POPUP, (UINT_PTR)mConf, L"&Configuración");
        HMENU mHerr = CreatePopupMenu();
        AppendMenuW(mHerr, MF_STRING, 2003, L"Iniciar o detener la grabación\tCtrl+R");
        AppendMenuW(mHerr, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(mHerr, MF_STRING, 2004, L"Gestor de pisadores...\tCtrl+K");
        AppendMenuW(barraM, MF_POPUP, (UINT_PTR)mHerr, L"&Herramientas");
        HMENU mAyuda = CreatePopupMenu();
        AppendMenuW(mAyuda, MF_STRING, 2020, L"Manual de ayuda...\tF1");
        AppendMenuW(mAyuda, MF_STRING, 2021, L"Historial de cambios...\tCtrl+H");
        AppendMenuW(mAyuda, MF_STRING, 2022, L"Buscar actualizaciones...\tCtrl+Alt+U");
        AppendMenuW(mAyuda, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(mAyuda, MF_STRING, 2023, L"Acerca de...\tF2");
        AppendMenuW(mAyuda, MF_STRING, 2024, L"Contactar por e-mail...\tCtrl+E");
        AppendMenuW(barraM, MF_POPUP, (UINT_PTR)mAyuda, L"A&yuda");
        SetMenu(h, barraM);
      }
      HWND gPr = grupo(h, L"Principal", 8, 94, 456, 280);
      HWND gAu = grupo(h, L"Auxiliar", 472, 94, 456, 280);
      hLista[0] = CreateWindowExW(WS_EX_CLIENTEDGE, L"LISTBOX", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_VSCROLL | LBS_NOTIFY,
                                  12, 24, 432, 226, gPr, (HMENU)1000, nullptr, nullptr);
      olp::setAccessibleName(hLista[0], L"Lista principal");
      hLista[1] = CreateWindowExW(WS_EX_CLIENTEDGE, L"LISTBOX", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_VSCROLL | LBS_NOTIFY,
                                  12, 24, 432, 226, gAu, (HMENU)1001, nullptr, nullptr);
      olp::setAccessibleName(hLista[1], L"Lista auxiliar");
      // Los botones de cada lista no van adentro del recuadro: van en la barra de abajo, junto a
      // Grabar, Exportar lista, Configuración y Conectar. Sin WS_TABSTOP: el recorrido con Tab pasa
      // sólo por las dos listas (pedido de Rubén); los botones se usan con el mouse o con los atajos.
      struct BotonBarra { const wchar_t* texto; const wchar_t* nombre; int id; int ancho; };
      const BotonBarra barra[] = {
          {L"Añadir archivos", L"Añadir archivos a Principal", 110, 132},
          {L"Reproducir",      L"Reproducir la lista Principal", 111, 112},
          {L"Detener",         L"Detener la lista Principal",    112, 104},
          {L"Siguiente",       L"Siguiente de la lista Principal", 113, 112},
          {L"Añadir archivos", L"Añadir archivos a Auxiliar",    210, 132},
          {L"Reproducir",      L"Reproducir la lista Auxiliar",  211, 112},
          {L"Detener",         L"Detener la lista Auxiliar",     212, 104},
      };
      int xBarra = 8, ocultos = 0, xAuxiliar = 0;
      for (const BotonBarra& b : barra) {
        // Antes de los tres de Auxiliar se deja un hueco: no parece una fila de siete iguales.
        if (b.id == 210) { xBarra += 30; xAuxiliar = xBarra; }
        HWND boton = CreateWindowW(L"BUTTON", b.texto, WS_CHILD | WS_VISIBLE, xBarra, 50, b.ancho, 36,
                                   h, (HMENU)(INT_PTR)b.id, nullptr, nullptr);
        // Visibles y con su función, pero fuera del árbol accesible: el lector no los anuncia por
        // ninguna vía. Se usan con los atajos, que están en la ayuda F1 y en el registro.
        if (olp::ocultarAlLector(boton)) ocultos++;
        xBarra += b.ancho + 6;
      }
      // Una raya en el hueco separa los cuatro de Principal de los tres de Auxiliar. Es un adorno:
      // no se recorre con Tab y tampoco la anuncia el lector.
      HWND raya = CreateWindowW(L"STATIC", L"", WS_CHILD | WS_VISIBLE | SS_ETCHEDVERT, xAuxiliar - 17, 50,
                                2, 36, h, nullptr, nullptr, nullptr);
      if (raya) olp::ocultarAlLector(raya);
      {
        char linea[160];
        snprintf(linea, sizeof(linea),
                 "accesibilidad: %d de 7 botones de la barra quedaron fuera del árbol accesible", ocultos);
        olp::anotar(linea);
      }

      CreateWindowW(L"STATIC", L"Zona de micrófonos", WS_CHILD | WS_VISIBLE, 8, 382, 920, 20, h, nullptr, nullptr, nullptr);
      HWND gMic = grupo(h, L"Micrófonos", 8, 402, 456, 120);
      for (int i = 0; i < 10; i++) {
        wchar_t t[32];
        swprintf_s(t, L"Mic %d", i + 1);
        HWND b = CreateWindowW(L"BUTTON", t, WS_CHILD | WS_VISIBLE | WS_TABSTOP, 12 + (i % 5) * 88, 24 + (i / 5) * 44, 84, 34, gMic, (HMENU)(INT_PTR)(300 + i), nullptr, nullptr);
        if (i > 0) olp::setAccessibleName(b, L"Micrófono 2 y siguientes, pendiente en esta versión");
      }
      HWND gLin = grupo(h, L"Líneas de entrada", 472, 402, 456, 120);
      for (int i = 0; i < 10; i++) {
        wchar_t t[40];
        swprintf_s(t, L"Línea %d", i + 1);
        HWND b = CreateWindowW(L"BUTTON", t, WS_CHILD | WS_VISIBLE | WS_TABSTOP, 12 + (i % 5) * 88, 24 + (i / 5) * 44, 84, 34, gLin, (HMENU)(INT_PTR)(320 + i), nullptr, nullptr);
        olp::setAccessibleName(b, L"Línea de entrada, pendiente en esta versión");
      }
      for (int i = 0; i < 10; i++) {
        wchar_t t[16];
        swprintf_s(t, L"R%d", i + 1);
        HWND b = CreateWindowW(L"BUTTON", t, WS_CHILD | WS_VISIBLE | WS_TABSTOP, 8 + i * 92, 530, 88, 32, h, (HMENU)(INT_PTR)(340 + i), nullptr, nullptr);
        olp::setAccessibleName(b, L"Botón R, pendiente en esta versión");
      }
      HWND gCar = grupo(h, L"Cartuchera de pisadores", 8, 570, 920, 120);
      CreateWindowW(L"STATIC", L"Página 1", WS_CHILD | WS_VISIBLE, 12, 24, 80, 22, gCar, nullptr, nullptr, nullptr);
      for (int i = 0; i < 10; i++) {
        wchar_t t[8];
        if (i < 9) swprintf_s(t, L"%d", i + 1); else swprintf_s(t, L"0");
        HWND b = CreateWindowW(L"BUTTON", t, WS_CHILD | WS_VISIBLE | WS_TABSTOP, 96 + i * 46, 22, 42, 30, gCar, (HMENU)(INT_PTR)(360 + i), nullptr, nullptr);
        olp::setAccessibleName(b, L"Tocar el pisador de este número");
      }
      CreateWindowW(L"BUTTON", L"Detener pisador", WS_CHILD | WS_VISIBLE | WS_TABSTOP, 560, 22, 170, 30, gCar, (HMENU)370, nullptr, nullptr);
      CreateWindowW(L"BUTTON", L"Editar pisadores", WS_CHILD | WS_VISIBLE | WS_TABSTOP, 738, 22, 170, 30, gCar, (HMENU)371, nullptr, nullptr);
      {
        std::vector<std::string> pis = leerPisadores();
        for (int i = 0; i < 10; i++) {
          std::string nombre, ruta;
          int vol = 100;
          partesPisador(pis[i], nombre, ruta, vol);
          std::wstring etiqueta = std::to_wstring(i + 1) + L" - " + (ruta.empty() ? std::wstring(L"Sin asignar") : (nombre.empty() ? olp::widen(ruta) : olp::widen(nombre)));
          HWND b = CreateWindowW(L"BUTTON", etiqueta.c_str(), WS_CHILD | WS_VISIBLE | WS_TABSTOP, 12 + (i % 5) * 182, 60 + (i / 5) * 30, 176, 26, gCar, (HMENU)(INT_PTR)(372 + i), nullptr, nullptr);
          olp::setAccessibleName(b, etiqueta.c_str());
        }
      }
      // Barra de arriba, primera fila: las acciones del programa. Va arriba de las dos listas.
      hGrabar = CreateWindowW(L"BUTTON", L"Grabar", WS_CHILD | WS_VISIBLE | WS_TABSTOP, 8, 8, 220, 36, h, (HMENU)116, nullptr, nullptr);
      CreateWindowW(L"BUTTON", L"Exportar lista", WS_CHILD | WS_VISIBLE | WS_TABSTOP, 236, 8, 220, 36, h, (HMENU)131, nullptr, nullptr);
      CreateWindowW(L"BUTTON", L"Configuración", WS_CHILD | WS_VISIBLE | WS_TABSTOP, 464, 8, 200, 36, h, (HMENU)130, nullptr, nullptr);
      hEmitir = CreateWindowW(L"BUTTON", L"Conectar", WS_CHILD | WS_VISIBLE | WS_TABSTOP, 672, 8, 160, 36, h, (HMENU)114, nullptr, nullptr);
      hMicro = CreateWindowW(L"BUTTON", L"Micrófono 1 al aire", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_AUTOCHECKBOX, 8, 700, 240, 30, h, (HMENU)117, nullptr, nullptr);
      hDuck = CreateWindowW(L"BUTTON", L"Atenuar la música cuando hablo", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_AUTOCHECKBOX, 256, 700, 340, 30, h, (HMENU)119, nullptr, nullptr);
      olp::setAccessibleName(hDuck, L"Atenuar la música cuando hablo por el micrófono");
      hEstado = CreateWindowExW(0, L"EDIT", L"Listo.", WS_CHILD | WS_VISIBLE | ES_READONLY | WS_TABSTOP, 8, 740, 920, 26, h, (HMENU)100, nullptr, nullptr);
      olp::setAccessibleName(hEstado, L"Estado");
      CreateWindowW(L"STATIC", L"Volumen del reproductor", WS_CHILD | WS_VISIBLE, 8, 776, 150, 20, h, nullptr, nullptr, nullptr);
      hVolRep = CreateWindowW(TRACKBAR_CLASSW, L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | TBS_HORZ, 160, 768, 140, 28, h, (HMENU)120, nullptr, nullptr);
      SendMessageW(hVolRep, TBM_SETRANGE, TRUE, MAKELPARAM(0, 100));
      olp::setAccessibleName(hVolRep, L"Volumen del reproductor en porcentaje");
      CreateWindowW(L"STATIC", L"Volumen general", WS_CHILD | WS_VISIBLE, 310, 816, 120, 20, h, nullptr, nullptr, nullptr);
      hVolGen = CreateWindowW(TRACKBAR_CLASSW, L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | TBS_HORZ, 432, 768, 140, 28, h, (HMENU)121, nullptr, nullptr);
      SendMessageW(hVolGen, TBM_SETRANGE, TRUE, MAKELPARAM(0, 100));
      olp::setAccessibleName(hVolGen, L"Volumen general de la emisión en porcentaje");
      CreateWindowW(L"STATIC", L"Ganancia del micrófono", WS_CHILD | WS_VISIBLE, 582, 816, 150, 20, h, nullptr, nullptr, nullptr);
      hGanMic = CreateWindowW(TRACKBAR_CLASSW, L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | TBS_HORZ, 736, 768, 140, 28, h, (HMENU)122, nullptr, nullptr);
      SendMessageW(hGanMic, TBM_SETRANGE, TRUE, MAKELPARAM(0, 150));
      olp::setAccessibleName(hGanMic, L"Ganancia del micrófono en porcentaje");
      hPicos = CreateWindowW(L"BUTTON", L"Avisar de picos con el lector de pantalla", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_AUTOCHECKBOX, 8, 808, 420, 30, h, (HMENU)140, nullptr, nullptr);
      hConsultar = CreateWindowW(L"BUTTON", L"Consultar niveles con el lector de pantalla", WS_CHILD | WS_VISIBLE | WS_TABSTOP, 436, 808, 340, 30, h, (HMENU)141, nullptr, nullptr);
      olp::setAccessibleName(hConsultar, L"Consultar niveles con el lector de pantalla");
      dejarSoloLasListasEnElRecorrido(h);
      hResetPicos = CreateWindowW(L"BUTTON", L"Restablecer picos", WS_CHILD | WS_VISIBLE, 784, 808, 144, 30, h, (HMENU)142, nullptr, nullptr);
      hVersion = CreateWindowW(L"STATIC", L"", WS_CHILD | WS_VISIBLE, 8, 848, 920, 22, h, (HMENU)118, nullptr, nullptr);
      std::wstring v = NOMBRE_VISIBLE;
      SetWindowTextW(hVersion, v.c_str());
      return 0;
    }
    case WM_COMMAND: {
      int id = LOWORD(w);
      // La lista que toma el foco pasa a ser la lista activa: Enter, S, N y Control+A actúan sobre ella.
      if (LOWORD(w) == 1000 && HIWORD(w) == LBN_SETFOCUS) { bandaActual = 0; asegurarVisible(h, hLista[0]); }
      if (LOWORD(w) == 1001 && HIWORD(w) == LBN_SETFOCUS) { bandaActual = 1; asegurarVisible(h, hLista[1]); }
      // Sólo los botones de verdad: las notificaciones de los controles (por ejemplo la barra de
      // estado cada vez que recibe el foco) llegan por acá también y ensuciaban el registro.
      if (HIWORD(w) == 0 || HIWORD(w) == BN_CLICKED) {
        olp::pasoInterfaz("interfaz: atendiendo un botón");
        HWND quien = (HWND)l;
        wchar_t texto[128] = L"";
        if (quien) GetWindowTextW(quien, texto, 128);
        wchar_t linea[220];
        swprintf_s(linea, L"interfaz: botón %d %s", id, texto);
        olp::anotar(linea);
      }
      if (id >= 110 && id <= 113) {
        switch (id - 110) {
          case 0: agregarArchivos(0); break;
          case 1: motor.reproducir(0, (int)SendMessageW(hLista[0], LB_GETCURSEL, 0, 0)); break;
          case 2: motor.detenerPista(0); decir(L"Principal detenido."); break;
          case 3: motor.siguiente(0); break;
        }
        return 0;
      }
      if (id >= 210 && id <= 212) {
        switch (id - 210) {
          case 0: agregarArchivos(1); break;
          case 1: motor.reproducir(1, (int)SendMessageW(hLista[1], LB_GETCURSEL, 0, 0)); break;
          case 2: motor.detenerPista(1); decir(L"Auxiliar detenido."); break;
        }
        return 0;
      }
      if (id >= 300 && id <= 309) {
        if (id == 300) {
          bool abierto = !motor.estado().microfono;
          SendMessageW(hMicro, BM_SETCHECK, abierto ? BST_CHECKED : BST_UNCHECKED, 0);
          motor.microfono(abierto);
          decir(abierto ? L"Micrófono 1 al aire." : L"Micrófono 1 cerrado.");
        } else {
          pendiente(L"ese micrófono");
        }
        return 0;
      }
      if (id >= 320 && id <= 329) { pendiente(L"las líneas de entrada"); return 0; }
      if (id >= 340 && id <= 349) { pendiente(L"los botones R"); return 0; }
      if (id >= 360 && id <= 369) { tocarPisador(id - 360); return 0; }
      if (id >= 372 && id <= 381) { tocarPisador(id - 372); return 0; }
      switch (id) {
        case 114: if (motor.estado().emitiendo) desconectar(); else conectar(); return 0;
        case 116: grabar(!motor.estado().grabando); return 0;
        case 117: {
          bool abierto = SendMessageW(hMicro, BM_GETCHECK, 0, 0) == BST_CHECKED;
          motor.microfono(abierto);
          decir(abierto ? L"Micrófono 1 al aire." : L"Micrófono 1 cerrado.");
          return 0;
        }
        case 119: {
          bool atenuar = SendMessageW(hDuck, BM_GETCHECK, 0, 0) == BST_CHECKED;
          motor.atenuadorPorVoz(atenuar);
          cfg.duckMic = atenuar;
          cfg.saveComo(cfg.dir() + "\\ajustes-cpp.json");
          decir(atenuar ? L"La música se atenúa cuando hablo." : L"La música ya no se atenúa.");
          return 0;
        }
        case 140: {
          avisarPicos = SendMessageW(hPicos, BM_GETCHECK, 0, 0) == BST_CHECKED;
          decir(avisarPicos ? L"Te aviso cuando la salida pase de menos un decibel." : L"Ya no te aviso de los picos.");
          return 0;
        }
        case 141: {
          olpb::Estado e = motor.estado();
          wchar_t t[160];
          swprintf_s(t, L"Pico de salida: %.1f decibeles. Muestras saturadas: %d.", e.picoDb, e.saturados);
          decir(t);
          return 0;
        }
        case 142: motor.reiniciarPicos(); saturacionAvisada = false; decir(L"Picos restablecidos."); return 0;
        case 130: abrirConfiguracion(); return 0;
        case 2001: DestroyWindow(h); return 0;
        case 2002: abrirConfiguracion(1, 5); return 0;      // Audio > Encoders
        case 2003: grabar(!motor.estado().grabando); return 0;
        case 2004: abrirPisadores(); return 0;
        case 2020: mostrarManualWx(hMain, L""); return 0;
        case 2021: mostrarCambiosWx(hMain); return 0;
        case 2022: menuBuscarActualizaciones(); return 0;
        case 2023: menuAcercaDe(); return 0;
        case 2024: menuContactar(); return 0;
        case 131: exportarLista(); return 0;
        case 370: motor.detenerPisador(); decir(L"Pisador detenido."); return 0;
        case 371: abrirPisadores(); return 0;
      }
      return 0;
    }
    case WM_HSCROLL: {
      if ((HWND)l == hVolRep) motor.volumenReproductor((int)SendMessageW(hVolRep, TBM_GETPOS, 0, 0));
      else if ((HWND)l == hVolGen) motor.volumenGeneral((int)SendMessageW(hVolGen, TBM_GETPOS, 0, 0));
      else if ((HWND)l == hGanMic) motor.gananciaMicrofono((int)SendMessageW(hGanMic, TBM_GETPOS, 0, 0));
      return 0;
    }
    case WM_VSCROLL: {
      SCROLLINFO si = {sizeof si};
      si.fMask = SIF_ALL;
      GetScrollInfo(h, SB_VERT, &si);
      int destino = desplazamiento;
      switch (LOWORD(w)) {
        case SB_LINEUP: destino -= 40; break;
        case SB_LINEDOWN: destino += 40; break;
        case SB_PAGEUP: destino -= (int)si.nPage; break;
        case SB_PAGEDOWN: destino += (int)si.nPage; break;
        case SB_THUMBTRACK:
        case SB_THUMBPOSITION: destino = si.nTrackPos; break;
        case SB_TOP: destino = 0; break;
        case SB_BOTTOM: destino = altoDelContenido(h); break;
        default: return 0;
      }
      desplazarA(h, destino);
      return 0;
    }
    case WM_SIZE:
      ajustarBarraDeDesplazamiento(h);
      return 0;
    case WM_TIMER: {
      // Si el control que tiene el foco quedó abajo del borde de la ventana, se corre el contenido
      // hasta dejarlo a la vista: así, con el lector, todo lo que se recorre con Tab se ve.
      {
        HWND foco = GetFocus();
        if (foco && h == GetAncestor(foco, GA_PARENT)) asegurarVisible(h, foco);
      }
      olp::pasoInterfaz("interfaz: actualizando la barra de estado");
      olpb::Estado e = motor.estado();
      std::wstring texto = L"Principal: ";
      texto += e.sonandoPrincipal ? (e.pistaPrincipal.empty() ? L"en pausa." : L"suena " + olp::widen(e.pistaPrincipal)) : std::wstring(L"detenido.");
      texto += L"  Auxiliar: ";
      texto += e.sonandoAuxiliar ? (e.pistaAuxiliar.empty() ? L"en pausa." : L"suena " + olp::widen(e.pistaAuxiliar)) : std::wstring(L"detenido.");
      texto += e.emitiendo ? L"  Emitiendo." : L"  Sin emitir.";
      // Con el servidor integrado, además dice cuántos oyentes hay conectados.
      bool hayIntegrado = false;
      for (const auto& c : cfg.encoders) if (c.tipo == "Servidor integrado") { hayIntegrado = true; break; }
      if (e.emitiendo && hayIntegrado) {
        int oy = motor.oyentesIntegrado();
        if (oy >= 0) texto += oy == 1 ? L" Un oyente conectado." : L" " + std::to_wstring(oy) + L" oyentes conectados.";
      }
      if (e.pisando) texto += L"  Pisador: " + olp::widen(e.pistaPisador) + L".";
      if (e.grabando) texto += L"  Grabando.";
      SetWindowTextW(hEstado, texto.c_str());
      for (int b = 0; b < 2; b++) {
        std::string pista = b == 0 ? e.pistaPrincipal : e.pistaAuxiliar;
        bool suena = b == 0 ? e.sonandoPrincipal : e.sonandoAuxiliar;
        if (suena && !pista.empty() && pista != ultimaPista[b]) {
          ultimaPista[b] = pista;
          decir((b == 0 ? L"Suena en Principal " : L"Suena en Auxiliar ") + olp::widen(pista));
        }
      }
      if (avisarPicos) {
        DWORD ahora = GetTickCount();
        if (e.picoDb >= -1.0 && ahora - ultimoAvisoPico > 5000) {
          ultimoAvisoPico = ahora;
          wchar_t t[80];
          swprintf_s(t, L"Pico de salida: %.1f decibeles.", e.picoDb);
          decir(t);
        }
      }
      olp::pasoInterfaz("interfaz: barra de estado lista");
      if (e.avisosSalida != avisosSalidaVistos) {
        avisosSalidaVistos = e.avisosSalida;
        olp::anotar("audio: " + e.avisoSalida);
        decir(L"La salida de sonido dejó de responder: " + olp::widen(e.avisoSalida) +
              L". El programa sigue abierto.");
      }
      if (e.saturados > 0 && !saturacionAvisada) {
        saturacionAvisada = true;
        decir(L"La señal de salida está saturando. Baja la ganancia o el volumen general.");
      }
      if (e.emitiendo != ultimoEmision) {
        ultimoEmision = e.emitiendo;
        SetWindowTextW(hEmitir, e.emitiendo ? L"Desconectar" : L"Conectar");
      }
      if (e.grabando != ultimoGrabando) {
        ultimoGrabando = e.grabando;
        SetWindowTextW(hGrabar, e.grabando ? L"Detener grabación" : L"Grabar");
      }
      return 0;
    }
    case WM_CLOSE:
      guardarAjustes();
      motor.terminar();
      DestroyWindow(h);
      return 0;
    case WM_DESTROY:
      PostQuitMessage(0);
      return 0;
  }
  return DefWindowProcW(h, m, w, l);
}

// Vigilante de la interfaz: si el hilo principal deja de atender mensajes, lo anota con la pila de
// ese hilo, para poder ver después en qué llamada se quedó. Sin esto, un cuelgue no deja rastro.
static std::atomic<DWORD> hiloInterfaz{0};
static std::atomic<bool> vigilanteActivo{false};

static DWORD WINAPI hiloVigilante(LPVOID) {
  bool avisado = false;
  DWORD cuandoAviso = 0;
  while (vigilanteActivo.load()) {
    Sleep(1000);
    const DWORD ahora = GetTickCount();
    const DWORD esperando = (DWORD)(olp::milisegundosSinLatido() / 1000);
    if (esperando >= 4 && (!avisado || (ahora - cuandoAviso) > 10000)) {
      avisado = true;
      cuandoAviso = ahora;
      char linea[256];
      std::snprintf(linea, sizeof(linea),
                    "vigilante: la interfaz lleva %lu segundos sin responder", (unsigned long)esperando);
      olp::anotar(linea);
      // Pila del hilo de la interfaz: las direcciones de vuelta alcanzan para ubicar la llamada.
      HANDLE hilo = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_QUERY_INFORMATION,
                               FALSE, hiloInterfaz.load());
      if (hilo) {
        if (SuspendThread(hilo) != (DWORD)-1) {
          CONTEXT ctx = {};
          ctx.ContextFlags = CONTEXT_CONTROL;
          if (GetThreadContext(hilo, &ctx)) {
            const unsigned long long* pila = (const unsigned long long*)ctx.Rsp;
            for (int i = 0; i < 24; i++) {
              unsigned long long valor = 0;
              SIZE_T leidos = 0;
              if (!ReadProcessMemory(GetCurrentProcess(), pila + i, &valor, sizeof(valor), &leidos) ||
                  leidos != sizeof(valor))
                break;
              std::snprintf(linea, sizeof(linea), "  interfaz bloqueada, pila %02d: 0x%llx", i, valor);
              olp::anotar(linea);
            }
          }
          ResumeThread(hilo);
        }
        CloseHandle(hilo);
      }
    }
    if (esperando < 2) avisado = false;
  }
  return 0;
}

// La base del programa se guarda al arrancar y no se vuelve a preguntar: preguntarla desde el
// manejador de fallas puede necesitar el candado del cargador de Windows, y ahí es justo donde se
// traba todo.
static const void* basePrograma = nullptr;
static std::atomic<bool> fallaYaAnotada{false};

// Cualquier falla que no se atrape queda escrita y avisada: nunca un cierre callado. La falla se
// anota PRIMERO, sin pila, y la pila se captura después: capturarla antes fue lo que colgó la
// ventana, porque si la falla ocurrió con el candado del cargador tomado (adentro de una carga de
// biblioteca, por ejemplo), capturar la pila lo vuelve a pedir en el mismo hilo y no vuelve nunca.
static LONG WINAPI alFallar(EXCEPTION_POINTERS* info) {
  const unsigned long codigo = info && info->ExceptionRecord ? info->ExceptionRecord->ExceptionCode : 0;
  const void* donde = info && info->ExceptionRecord ? info->ExceptionRecord->ExceptionAddress : nullptr;
  if (!fallaYaAnotada.exchange(true)) olp::anotarFallaSinPila(codigo, donde, basePrograma);
  void* pila[24] = {nullptr};
  const USHORT cuantos = CaptureStackBackTrace(0, 24, pila, nullptr);
  olp::anotarPila(pila, (int)cuantos, basePrograma);
  std::wstring aviso = L"El programa falló al arrancar. Código " + std::to_wstring(codigo) +
                       L". Quedó anotado en " + olp::widen(olp::rutaDelRegistro()) + L".";
  olp::hablar(nullptr, aviso);
  MessageBoxW(nullptr, aviso.c_str(), L"Ol Producciones Broadcaster", MB_OK | MB_ICONERROR);
  return EXCEPTION_EXECUTE_HANDLER;
}

// Primer aviso de la falla, antes de que Windows desenrolle la pila. Acá NO se captura la pila y no
// se hace ninguna llamada que pueda esperar: sólo se deja anotado el código y la dirección. No la
// atiende: la deja seguir hasta el filtro de arriba.
static LONG WINAPI alFallarPrimero(EXCEPTION_POINTERS* info) {
  if (!info || !info->ExceptionRecord) return EXCEPTION_CONTINUE_SEARCH;
  const unsigned long codigo = info->ExceptionRecord->ExceptionCode;
  if (codigo != 0x80000003UL && codigo != 0xC0000005UL && codigo != 0xC0000409UL)
    return EXCEPTION_CONTINUE_SEARCH;
  if (!fallaYaAnotada.exchange(true))
    olp::anotarFallaSinPila(codigo, info->ExceptionRecord->ExceptionAddress, basePrograma);
  return EXCEPTION_CONTINUE_SEARCH;
}

// Arranca de verdad. Todo lo que puede fallar está acá adentro, adentro de un try.
static int arrancar(HINSTANCE hi, int show) {
  basePrograma = (const void*)GetModuleHandleW(nullptr);
  olp::anotar("arranque: preparando la aplicación");
  // Si alguna vez se escribe fuera de un bloque de memoria, que Windows lo diga en el acto con su
  // código propio en vez de dejarlo pasar y caerse más tarde en cualquier lado.
  HeapSetInformation(nullptr, HeapEnableTerminationOnCorruption, nullptr, 0);
  CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
  INITCOMMONCONTROLSEX ic = { sizeof ic, ICC_BAR_CLASSES | ICC_STANDARD_CLASSES | ICC_TAB_CLASSES };
  InitCommonControlsEx(&ic);
  // La biblioteca de NVDA se carga acá, temprano y una sola vez, en el hilo principal: cargarla en
  // medio de una operación era dejar la carga de una biblioteca en el peor momento posible.
  olp::prepararVoz();
  olp::anotar("arranque: voz preparada");
  olp::anotar("arranque: leyendo los ajustes");
  cfg = olp::Config::load();
  olp::anotar("arranque: ajustes leídos, " + std::to_string(cfg.mainList.size()) + " pistas en Principal y " +
              std::to_string(cfg.auxList.size()) + " en Auxiliar");

  WNDCLASSW wc = {};
  wc.lpfnWndProc = proc; wc.hInstance = hi; wc.lpszClassName = L"OlpBroadcastCpp";
  wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1); wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
  RegisterClassW(&wc);
  std::wstring titulo = NOMBRE_VISIBLE;
  // La ventana nunca más alta que el área de trabajo del monitor: si el contenido no entra, se
  // desplaza con la barra o con Page Up y Page Down. Nunca controles fuera del borde.
  RECT trabajo = {0, 0, 1024, 700};
  {
    // Se piden las dos medidas y se toma la más chica: con escalado de pantalla una puede venir en
    // píxeles reales y la otra en el espacio en el que Windows dibuja esta ventana, y quedarse con
    // la grande es justo lo que deja el borde abajo de la barra de tareas.
    RECT spi = {0, 0, 0, 0};
    bool haySpi = SystemParametersInfoW(SPI_GETWORKAREA, 0, &spi, 0) && spi.right > spi.left &&
                  spi.bottom > spi.top;
    if (haySpi) trabajo = spi;
    MONITORINFO mi = {sizeof mi};
    HMONITOR mon = MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY);
    if (mon && GetMonitorInfoW(mon, &mi) && mi.rcWork.right > mi.rcWork.left &&
        mi.rcWork.bottom > mi.rcWork.top) {
      if (!haySpi || (mi.rcWork.bottom - mi.rcWork.top) < (trabajo.bottom - trabajo.top) ||
          (mi.rcWork.right - mi.rcWork.left) < (trabajo.right - trabajo.left))
        trabajo = mi.rcWork;
    }
  }
  const int altoDisponible = (int)(trabajo.bottom - trabajo.top) - 30;
  const int anchoDisponible = (int)(trabajo.right - trabajo.left) - 20;
  const int altoVentana = altoDisponible < 900 ? (altoDisponible < 420 ? 420 : altoDisponible) : 900;
  // Un poco más ancha que el contenido (928): si aparece la barra de desplazamiento, no tapa nada.
  const int anchoVentana = anchoDisponible < 980 ? (anchoDisponible < 640 ? 640 : anchoDisponible) : 980;
  hMain = CreateWindowExW(WS_EX_CONTROLPARENT, wc.lpszClassName, titulo.c_str(),
                          WS_OVERLAPPEDWINDOW | WS_VSCROLL,
                          CW_USEDEFAULT, CW_USEDEFAULT, anchoVentana, altoVentana, nullptr, nullptr, hi,
                          nullptr);
  if (hMain) {
    // Encaje definitivo: ahora la ventana existe, así que se mide el monitor donde quedó, se
    // descuenta el marco real (título y bordes) y se coloca entera dentro del área de trabajo.
    // Medir antes de crearla era el error: el tamaño que se pide y el que Windows termina mostrando
    // no siempre son el mismo.
    HMONITOR monitor = MonitorFromWindow(hMain, MONITOR_DEFAULTTONEAREST);
    MONITORINFO mi = {sizeof mi};
    if (monitor && GetMonitorInfoW(monitor, &mi)) {
      RECT marco = {0, 0, 928, altoDelContenido(hMain)};
      AdjustWindowRectEx(&marco, (DWORD)GetWindowLongPtrW(hMain, GWL_STYLE), FALSE,
                         (DWORD)GetWindowLongPtrW(hMain, GWL_EXSTYLE));
      int ancho = marco.right - marco.left;
      int alto = marco.bottom - marco.top;
      const int anchoLibre = (int)(mi.rcWork.right - mi.rcWork.left);
      const int altoLibre = (int)(mi.rcWork.bottom - mi.rcWork.top);
      if (ancho > anchoLibre) ancho = anchoLibre;
      if (alto > altoLibre) alto = altoLibre;
      if (ancho < 640) ancho = 640;
      if (alto < 420) alto = 420;
      SetWindowPos(hMain, nullptr, mi.rcWork.left + (anchoLibre - ancho) / 2, mi.rcWork.top, ancho,
                   alto, SWP_NOZORDER);
      olp::anotar("ventana: encajada en " + std::to_string(ancho) + "x" + std::to_string(alto) +
                  " dentro del área de trabajo " + std::to_string(anchoLibre) + "x" +
                  std::to_string(altoLibre));
    }
    // Queda anotado con qué medidas se abrió y si el contenido entra o hay que desplazarlo: es lo
    // que permite saber, desde el registro, si la ventana quedó fuera de la pantalla.
    RECT cliente = {0, 0, 0, 0};
    GetClientRect(hMain, &cliente);
    olp::anotar("ventana: " + std::to_string(anchoVentana) + "x" + std::to_string(altoVentana) +
                ", área de trabajo " + std::to_string((int)(trabajo.right - trabajo.left)) + "x" +
                std::to_string((int)(trabajo.bottom - trabajo.top)) + ", contenido " +
                std::to_string(altoDelContenido(hMain)) + ", cliente " +
                std::to_string((int)cliente.bottom) +
                (cliente.bottom < altoDelContenido(hMain) ? ", se desplaza con Page Up y Page Down"
                                                          : ", entra entero"));
    ajustarBarraDeDesplazamiento(hMain);
  }
  if (!hMain) {
    olp::anotar("arranque: no se pudo crear la ventana principal");
    std::wstring aviso = L"No se pudo crear la ventana principal. Quedó anotado en " +
                         olp::widen(olp::rutaDelRegistro()) + L".";
    olp::hablar(nullptr, aviso);
    MessageBoxW(nullptr, aviso.c_str(), L"Ol Producciones Broadcaster", MB_OK | MB_ICONERROR);
    return 1;
  }
  olp::anotar("arranque: ventana principal creada");
  ShowWindow(hMain, show);

  motor.ponerLista(0, cfg.mainList);
  motor.ponerLista(1, cfg.auxList);
  std::string error;
  olp::anotar("arranque: abriendo el motor de audio");
  if (!motor.iniciar(dispositivoSalidaDeConfig(), error)) {
    olp::anotar("arranque: sin salida de sonido: " + error);
    std::wstring aviso = L"Sin salida de sonido: " + olp::widen(error) + L". El programa sigue abierto.";
    SetWindowTextW(hEstado, aviso.c_str());
    decir(aviso);
  }
  motor.cambiarMicrofono(indiceMicroDeConfig(), error);
  motor.volumenReproductor(cfg.mainVol);
  motor.volumenGeneral(cfg.masterVol);
  motor.gananciaMicrofono(cfg.micGain[0]);
  motor.efectosMicrofono(cfg.efectosMic);
  motor.locucionesHorarias(cfg.hourSpeech, cfg.halfHour, cfg.hourFolder, cfg.hourVolume);
  motor.parrilla(cfg.parrilla, cfg.parrillaVolumen);
  motor.atenuadorPorVoz(cfg.duckMic);
  SendMessageW(hDuck, BM_SETCHECK, cfg.duckMic ? BST_CHECKED : BST_UNCHECKED, 0);
  SendMessageW(hVolRep, TBM_SETPOS, TRUE, cfg.mainVol);
  SendMessageW(hVolGen, TBM_SETPOS, TRUE, cfg.masterVol);
  SendMessageW(hGanMic, TBM_SETPOS, TRUE, cfg.micGain[0]);
  refrescarLista(0);
  refrescarLista(1);
  SetTimer(hMain, 1, 500, nullptr);
  aplicarPuente();
  // Actualización automática: sólo si el canal tiene una versión mayor, y nunca dos veces con el
  // mismo instalador en el día (si algo sale mal, no puede dejar el programa cerrándose solo).
  olp::anotar(std::string("arranque: versión ") + VERSION + ", buscando actualización");
  olp::autoActualizarSilencioso(hMain, URL_VERSION, VERSION);
  // El foco arranca en la lista Principal: es lo primero que se usa y lo primero que se anuncia.
  if (hLista[0]) SetFocus(hLista[0]);
  olp::anotar("atajos activos: Control+1 Principal, Control+2 Auxiliar, Enter o P reproducir la lista "
              "activa, S detener la lista activa, N siguiente, Control+A agregar a Principal, "
              "Control+Mayús+A agregar a Auxiliar, Control+P reproducir Auxiliar, Control+S detener "
              "Auxiliar, Control+T emisión, Control+R grabación, Control+O Configuración, M micrófono, "
              "Control+L restablecer picos, Control+K gestor de pisadores, Control+H historial de cambios, "
              "Control+E contactar por e-mail, F2 acerca de, Page Up y Page Down desplazar la ventana, "
              "F11 qué suena, F12 compilación, F1 ayuda, y la barra de menú con Alt");
  olp::anotar("arranque: listo");
  decir(std::wstring(NOMBRE_VISIBLE) + L", listo. Principal tiene " +
        std::to_wstring(cfg.mainList.size()) + L" pistas y Auxiliar " + std::to_wstring(cfg.auxList.size()) + L".");

  hiloInterfaz = GetCurrentThreadId();
  olp::latir();
  vigilanteActivo = true;
  if (HANDLE v = CreateThread(nullptr, 0, hiloVigilante, nullptr, 0, nullptr)) {
    olp::anotar("vigilante: activo, revisa cada 1 s");
    CloseHandle(v);
  } else {
    olp::anotar("vigilante: NO arrancó");
  }

  MSG msg;
  while (GetMessageW(&msg, nullptr, 0, 0)) {
    olp::latir();
    if (atajoAviso(msg)) continue;
    if (hMain && (msg.hwnd == hMain || IsChild(hMain, msg.hwnd))) { if (atajo(msg)) continue; }
    if (hCfg && (msg.hwnd == hCfg || IsChild(hCfg, msg.hwnd)) && msg.message == WM_KEYDOWN && msg.wParam == VK_F1) { ayudaDeSeccion(); continue; }
    // El recorrido con Tab (y Shift+Tab, flechas dentro de un grupo) lo hace IsDialogMessage: sin
    // esta llamada el foco se queda en el marco de la ventana y el lector no anuncia ningún control.
    if (hMain && IsDialogMessageW(hMain, &msg)) continue;
    if (hPis && IsWindowVisible(hPis) && IsDialogMessageW(hPis, &msg)) continue;
    TranslateMessage(&msg); DispatchMessageW(&msg);
  }
  puente.detener();
  emisorDirecto.detener();
  olp::anotar("cierre: el programa se cerró normalmente");
  return 0;
}

// Entrada del programa. Abre el registro primero de todo, atrapa cualquier excepción y, si algo
// falla, lo deja escrito y lo avisa en voz alta: nunca se cierra sin decir por qué.
int WINAPI wWinMain(HINSTANCE hi, HINSTANCE, PWSTR, int show) {
  olp::abrirRegistro();
  AddVectoredExceptionHandler(1, alFallarPrimero);
  SetUnhandledExceptionFilter(alFallar);
  try {
    return arrancar(hi, show);
  } catch (const std::exception& e) {
    olp::anotar(std::string("falla: ") + e.what());
    std::wstring aviso = L"El programa falló al arrancar: " + olp::widen(e.what()) +
                         L". Quedó anotado en " + olp::widen(olp::rutaDelRegistro()) + L".";
    olp::hablar(nullptr, aviso);
    MessageBoxW(nullptr, aviso.c_str(), L"Ol Producciones Broadcaster", MB_OK | MB_ICONERROR);
    return 1;
  } catch (...) {
    olp::anotar("falla sin explicación al arrancar");
    std::wstring aviso = L"El programa falló al arrancar sin decir por qué. Quedó anotado en " +
                         olp::widen(olp::rutaDelRegistro()) + L".";
    olp::hablar(nullptr, aviso);
    MessageBoxW(nullptr, aviso.c_str(), L"Ol Producciones Broadcaster", MB_OK | MB_ICONERROR);
    return 1;
  }
}

// Salida de audio a dispositivo del sistema.
// Linux: libasound (ALSA) cargada con dlopen, así el programa arranca igual en un equipo sin
// ALSA instalada: en ese caso abrir() falla con motivo y el núcleo sigue sin salida.
// No usa encabezados de ALSA para no exigir libasound-dev al compilar.
#include <olp/salida.h>

#include <cstdint>
#include <cstring>
#include <vector>

#ifndef _WIN32
#include <dlfcn.h>
#endif

namespace olp {

#ifdef _WIN32

// Windows: salida por waveOut (winmm), que está en todos los equipos y no obliga a instalar nada.
// Se usan varios bloques en cola para que el aire no se corte mientras el mezclador prepara el
// siguiente. El nombre del dispositivo puede ser "default" (el que Windows tenga por defecto) o un
// número de dispositivo.
#include <windows.h>
#include <mmsystem.h>

namespace {

const int kBloques = 6;          // bloques en cola
const int kFotogramasBloque = 1024;  // ~23 ms a 44,1 kHz

struct SalidaWindows {
  HWAVEOUT h = nullptr;
  WAVEHDR hdr[kBloques] = {};
  std::vector<short> datos[kBloques];
  int siguiente = 0;
  int canales = 2;
};

}  // namespace

Salida::~Salida() { cerrar(); }

bool Salida::abrir(const std::string& dispositivo, int canales, int frecuencia, std::string& error) {
  cerrar();
  UINT id = WAVE_MAPPER;
  if (!dispositivo.empty() && dispositivo != "default") {
    try { id = (UINT)std::stoul(dispositivo); } catch (...) { id = WAVE_MAPPER; }
  }
  WAVEFORMATEX fmt = {};
  fmt.wFormatTag = WAVE_FORMAT_PCM;
  fmt.nChannels = (WORD)canales;
  fmt.nSamplesPerSec = (DWORD)frecuencia;
  fmt.wBitsPerSample = 16;
  fmt.nBlockAlign = (WORD)(fmt.nChannels * fmt.wBitsPerSample / 8);
  fmt.nAvgBytesPerSec = fmt.nSamplesPerSec * fmt.nBlockAlign;
  SalidaWindows* w = new SalidaWindows();
  w->canales = canales;
  MMRESULT r = waveOutOpen(&w->h, id, &fmt, 0, 0, CALLBACK_NULL);
  if (r != MMSYSERR_NOERROR) {
    delete w;
    error = "no se pudo abrir el dispositivo de audio de Windows (código " + std::to_string((int)r) + ")";
    return false;
  }
  for (int i = 0; i < kBloques; i++) {
    w->datos[i].assign((size_t)kFotogramasBloque * (size_t)canales, 0);
    w->hdr[i].lpData = (LPSTR)w->datos[i].data();
    w->hdr[i].dwBufferLength = (DWORD)(w->datos[i].size() * sizeof(short));
    waveOutPrepareHeader(w->h, &w->hdr[i], sizeof(WAVEHDR));
    w->hdr[i].dwFlags |= WHDR_DONE;  // libres al empezar
  }
  win_ = w;
  dispositivo_ = dispositivo;
  canales_ = canales;
  frecuencia_ = frecuencia;
  escritos_ = 0;
  return true;
}

void Salida::cerrar() {
  SalidaWindows* w = (SalidaWindows*)win_;
  if (!w) return;
  if (w->h) {
    waveOutReset(w->h);
    for (int i = 0; i < kBloques; i++) {
      if (w->hdr[i].dwFlags & WHDR_PREPARED) waveOutUnprepareHeader(w->h, &w->hdr[i], sizeof(WAVEHDR));
    }
    waveOutClose(w->h);
  }
  delete w;
  win_ = nullptr;
}

bool Salida::escribir(const float* muestras, int cuadros) {
  SalidaWindows* w = (SalidaWindows*)win_;
  if (!w || !w->h || cuadros <= 0 || !muestras) return false;
  int hechos = 0;
  // Espera con límite: si el dispositivo deja de devolver bloques, se corta y se avisa. Antes esta
  // espera no tenía tope y el hilo de audio se quedaba girando para siempre, sin decir nada.
  const DWORD comienzo = GetTickCount();
  const DWORD topeMs = 500;
  while (hechos < cuadros) {
    // Buscar un bloque libre.
    int libre = -1;
    for (int i = 0; i < kBloques; i++) {
      int k = (w->siguiente + i) % kBloques;
      if (w->hdr[k].dwFlags & WHDR_DONE) { libre = k; break; }
    }
    if (libre < 0) {
      if (GetTickCount() - comienzo > topeMs) {
        motivo_ = "la salida de sonido dejó de devolver bloques";
        return false;
      }
      Sleep(2);
      continue;
    }
    int n = cuadros - hechos;
    if (n > kFotogramasBloque) n = kFotogramasBloque;
    short* dst = w->datos[libre].data();
    for (int i = 0; i < n * w->canales; i++) {
      float v = muestras[(size_t)hechos * w->canales + i];
      if (v > 1.0f) v = 1.0f;
      if (v < -1.0f) v = -1.0f;
      float s = v * 32767.0f;
      dst[i] = (short)(s >= 0 ? s + 0.5f : s - 0.5f);
    }
    w->hdr[libre].dwBufferLength = (DWORD)(n * w->canales * (int)sizeof(short));
    w->hdr[libre].dwFlags &= ~WHDR_DONE;
    if (waveOutWrite(w->h, &w->hdr[libre], sizeof(WAVEHDR)) != MMSYSERR_NOERROR) {
      motivo_ = "la salida de sonido rechazó el bloque";
      return false;
    }
    w->siguiente = (libre + 1) % kBloques;
    hechos += n;
    escritos_ += n;
  }
  return true;
}

#else  // Linux

namespace {

// Tipos y constantes de ALSA que necesitamos (valores fijos de la API pública).
using snd_pcm_t = void;
using snd_pcm_hw_params_t = void;
typedef long snd_pcm_sframes_t;
typedef unsigned long snd_pcm_uframes_t;
const int kStreamPlayback = 0;
const int kAccessRwInterleaved = 3;
const int kFormatS16Le = 2;

struct FuncionesAlsa {
  void* lib = nullptr;
  int (*pcm_open)(snd_pcm_t**, const char*, int, int) = nullptr;
  int (*pcm_close)(snd_pcm_t*) = nullptr;
  int (*pcm_drain)(snd_pcm_t*) = nullptr;
  int (*pcm_prepare)(snd_pcm_t*) = nullptr;
  int (*pcm_recover)(snd_pcm_t*, int, int) = nullptr;
  snd_pcm_sframes_t (*pcm_writei)(snd_pcm_t*, const void*, snd_pcm_uframes_t) = nullptr;
  const char* (*strerror)(int) = nullptr;
  int (*hw_params_malloc)(snd_pcm_hw_params_t**) = nullptr;
  void (*hw_params_free)(snd_pcm_hw_params_t*) = nullptr;
  int (*hw_params_any)(snd_pcm_t*, snd_pcm_hw_params_t*) = nullptr;
  int (*hw_params_set_access)(snd_pcm_t*, snd_pcm_hw_params_t*, int) = nullptr;
  int (*hw_params_set_format)(snd_pcm_t*, snd_pcm_hw_params_t*, int) = nullptr;
  int (*hw_params_set_channels)(snd_pcm_t*, snd_pcm_hw_params_t*, unsigned) = nullptr;
  int (*hw_params_set_rate_near)(snd_pcm_t*, snd_pcm_hw_params_t*, unsigned*, int*) = nullptr;
  int (*hw_params_set_period_time_near)(snd_pcm_t*, snd_pcm_hw_params_t*, unsigned*, int*) = nullptr;
  int (*hw_params_set_buffer_time_near)(snd_pcm_t*, snd_pcm_hw_params_t*, unsigned*, int*) = nullptr;
  int (*hw_params)(snd_pcm_t*, snd_pcm_hw_params_t*) = nullptr;
};

FuncionesAlsa* cargarAlsa(std::string& error) {
  static FuncionesAlsa f;
  static bool intentado = false;
  static std::string falla;
  if (intentado) {
    if (f.lib == nullptr) error = falla;
    return f.lib ? &f : nullptr;
  }
  intentado = true;
  const char* nombres[] = {"libasound.so.2", "libasound.so"};
  for (const char* n : nombres) {
    f.lib = dlopen(n, RTLD_NOW);
    if (f.lib) break;
  }
  if (!f.lib) { falla = "no está instalada la biblioteca de sonido (libasound)"; error = falla; return nullptr; }
  auto sym = [&](const char* n) { return dlsym(f.lib, n); };
  f.pcm_open = (decltype(f.pcm_open))sym("snd_pcm_open");
  f.pcm_close = (decltype(f.pcm_close))sym("snd_pcm_close");
  f.pcm_drain = (decltype(f.pcm_drain))sym("snd_pcm_drain");
  f.pcm_prepare = (decltype(f.pcm_prepare))sym("snd_pcm_prepare");
  f.pcm_recover = (decltype(f.pcm_recover))sym("snd_pcm_recover");
  f.pcm_writei = (decltype(f.pcm_writei))sym("snd_pcm_writei");
  f.strerror = (decltype(f.strerror))sym("snd_strerror");
  f.hw_params_malloc = (decltype(f.hw_params_malloc))sym("snd_pcm_hw_params_malloc");
  f.hw_params_free = (decltype(f.hw_params_free))sym("snd_pcm_hw_params_free");
  f.hw_params_any = (decltype(f.hw_params_any))sym("snd_pcm_hw_params_any");
  f.hw_params_set_access = (decltype(f.hw_params_set_access))sym("snd_pcm_hw_params_set_access");
  f.hw_params_set_format = (decltype(f.hw_params_set_format))sym("snd_pcm_hw_params_set_format");
  f.hw_params_set_channels = (decltype(f.hw_params_set_channels))sym("snd_pcm_hw_params_set_channels");
  f.hw_params_set_rate_near = (decltype(f.hw_params_set_rate_near))sym("snd_pcm_hw_params_set_rate_near");
  f.hw_params_set_period_time_near = (decltype(f.hw_params_set_period_time_near))sym("snd_pcm_hw_params_set_period_time_near");
  f.hw_params_set_buffer_time_near = (decltype(f.hw_params_set_buffer_time_near))sym("snd_pcm_hw_params_set_buffer_time_near");
  f.hw_params = (decltype(f.hw_params))sym("snd_pcm_hw_params");
  if (!f.pcm_open || !f.pcm_close || !f.pcm_writei || !f.hw_params_malloc || !f.hw_params_any || !f.hw_params) {
    falla = "la biblioteca de sonido no tiene las funciones esperadas";
    error = falla;
    dlclose(f.lib);
    f.lib = nullptr;
    return nullptr;
  }
  return &f;
}

inline int16_t a16(float v) {
  if (v > 1.0f) v = 1.0f;
  if (v < -1.0f) v = -1.0f;
  float s = v * 32767.0f;
  return (int16_t)(s >= 0 ? s + 0.5f : s - 0.5f);
}

}  // namespace

Salida::~Salida() { cerrar(); }

bool Salida::abrir(const std::string& dispositivo, int canales, int frecuencia, std::string& error) {
  cerrar();
  dispositivo_ = dispositivo.empty() ? "default" : dispositivo;
  canales_ = canales > 0 ? canales : 2;
  frecuencia_ = frecuencia > 0 ? frecuencia : 44100;
  FuncionesAlsa* f = cargarAlsa(error);
  if (!f) return false;

  snd_pcm_t* pcm = nullptr;
  int err = f->pcm_open(&pcm, dispositivo_.c_str(), kStreamPlayback, 0);
  if (err < 0) {
    error = std::string("no se pudo abrir «") + dispositivo_ + "»: " + (f->strerror ? f->strerror(err) : "error de ALSA");
    return false;
  }
  snd_pcm_hw_params_t* par = nullptr;
  if (f->hw_params_malloc(&par) < 0 || !par) {
    f->pcm_close(pcm);
    error = "no hay memoria para los parámetros de sonido";
    return false;
  }
  unsigned tasa = (unsigned)frecuencia_;
  int dir = 0;
  unsigned periodo = 50000;   // 50 ms
  unsigned bufer = 250000;    // 250 ms de colchón
  bool bien = true;
  if (f->hw_params_any(pcm, par) < 0) bien = false;
  if (bien && f->hw_params_set_access && f->hw_params_set_access(pcm, par, kAccessRwInterleaved) < 0) bien = false;
  if (bien && f->hw_params_set_format && f->hw_params_set_format(pcm, par, kFormatS16Le) < 0) bien = false;
  if (bien && f->hw_params_set_channels && f->hw_params_set_channels(pcm, par, (unsigned)canales_) < 0) bien = false;
  if (bien && f->hw_params_set_rate_near && f->hw_params_set_rate_near(pcm, par, &tasa, &dir) < 0) bien = false;
  if (bien && f->hw_params_set_period_time_near && f->hw_params_set_period_time_near(pcm, par, &periodo, &dir) < 0) bien = false;
  if (bien && f->hw_params_set_buffer_time_near && f->hw_params_set_buffer_time_near(pcm, par, &bufer, &dir) < 0) bien = false;
  if (bien && f->hw_params(pcm, par) < 0) bien = false;
  f->hw_params_free(par);
  if (!bien) {
    f->pcm_close(pcm);
    error = std::string("el dispositivo «") + dispositivo_ + "» no acepta 16 bits, " + std::to_string(canales_) + " canales a " + std::to_string(frecuencia_) + " Hz";
    return false;
  }
  if (f->pcm_prepare) f->pcm_prepare(pcm);
  funciones_ = f;
  pcm_ = pcm;
  escritos_ = 0;
  return true;
}

void Salida::cerrar() {
  if (!pcm_) return;
  FuncionesAlsa* f = (FuncionesAlsa*)funciones_;
  if (f) {
    if (f->pcm_drain) f->pcm_drain((snd_pcm_t*)pcm_);
    if (f->pcm_close) f->pcm_close((snd_pcm_t*)pcm_);
  }
  pcm_ = nullptr;
  funciones_ = nullptr;
}

bool Salida::escribir(const float* muestras, int cuadros) {
  if (!pcm_ || cuadros <= 0 || !muestras) return false;
  FuncionesAlsa* f = (FuncionesAlsa*)funciones_;
  if (!f || !f->pcm_writei) return false;
  std::vector<int16_t> pcm((size_t)cuadros * (size_t)canales_);
  for (int i = 0; i < cuadros * canales_; i++) pcm[(size_t)i] = a16(muestras[i]);
  long restantes = cuadros;
  const int16_t* p = pcm.data();
  int intentos = 0;
  while (restantes > 0) {
    snd_pcm_sframes_t n = f->pcm_writei((snd_pcm_t*)pcm_, p, (snd_pcm_uframes_t)restantes);
    if (n < 0) {
      if (intentos++ >= 2) return false;
      if (!f->pcm_recover || f->pcm_recover((snd_pcm_t*)pcm_, (int)n, 1) < 0) {
        if (f->pcm_prepare) f->pcm_prepare((snd_pcm_t*)pcm_);
      }
      continue;
    }
    restantes -= (long)n;
    p += (size_t)n * (size_t)canales_;
    escritos_ += (long)n;
  }
  return true;
}

#endif  // _WIN32

}  // namespace olp

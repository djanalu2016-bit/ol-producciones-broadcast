// Adaptador de salida de sonido para el reproductor de Servicios de Radio.
// Su reproductor pide cinco funciones de audio (cuál es la salida predeterminada, abrir, arrancar,
// escribir y cerrar). Acá se implementan sobre waveOut de Windows, que es la salida que ya usa el
// programa: no se suma ninguna biblioteca.
// En Linux quedan como respuestas vacías: su reproductor tiene un sumidero nulo para pruebas
// (dispositivo -3) que no toca esta capa.
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <mmsystem.h>

#include <atomic>
#include <condition_variable>
#include <mutex>

namespace {

const int kBloques = 4;          // cuatro bloques en vuelo: unos 90 ms a 1024 marcos
const int kUnderflow = -9981;    // el mismo código que devuelve PortAudio

struct SalidaNativa {
  HWAVEOUT aparato = nullptr;
  int canales = 2;
  int frecuencia = 44100;
  std::vector<short> datos[kBloques];
  WAVEHDR cabecera[kBloques] = {};
  std::mutex candado;
  std::condition_variable libre;
  int enVuelo = 0;
  int siguiente = 0;
  bool abierta = false;
  bool cerrando = false;
};

void CALLBACK alTerminarUnBloque(HWAVEOUT, UINT mensaje, DWORD_PTR usuario, DWORD_PTR, DWORD_PTR) {
  if (mensaje != WOM_DONE) return;
  auto* s = reinterpret_cast<SalidaNativa*>(usuario);
  if (!s) return;
  {
    std::lock_guard<std::mutex> g(s->candado);
    if (s->enVuelo > 0) --s->enVuelo;
  }
  s->libre.notify_one();
}

}  // namespace

extern "C" int srb_audio_default_output() { return 0; }   // 0 es el que elige Windows

extern "C" void* srb_audio_output_open(int device, double rate, int channels,
                                       unsigned long blocksize, double latency_s,
                                       int wasapi_autoconvert, char* err,
                                       std::size_t err_size) {
  (void)device; (void)latency_s; (void)wasapi_autoconvert;
  auto* s = new (std::nothrow) SalidaNativa();
  if (!s) return nullptr;
  s->canales = channels > 0 ? channels : 2;
  s->frecuencia = rate > 0 ? (int)rate : 44100;
  const int marcos = blocksize > 0 ? (int)blocksize : 1024;
  WAVEFORMATEX fmt = {};
  fmt.wFormatTag = WAVE_FORMAT_PCM;
  fmt.nChannels = (WORD)s->canales;
  fmt.nSamplesPerSec = (DWORD)s->frecuencia;
  fmt.wBitsPerSample = 16;
  fmt.nBlockAlign = (WORD)(s->canales * 2);
  fmt.nAvgBytesPerSec = fmt.nSamplesPerSec * fmt.nBlockAlign;
  const UINT id = device < 0 ? (UINT)WAVE_MAPPER : (UINT)device;
  if (waveOutOpen(&s->aparato, id, &fmt, (DWORD_PTR)alTerminarUnBloque, (DWORD_PTR)s,
                  CALLBACK_FUNCTION) != MMSYSERR_NOERROR) {
    if (err && err_size) std::snprintf(err, err_size, "no se pudo abrir la salida de sonido");
    delete s;
    return nullptr;
  }
  for (int i = 0; i < kBloques; ++i) {
    s->datos[i].assign((size_t)marcos * s->canales, 0);
    s->cabecera[i] = {};
    s->cabecera[i].lpData = (LPSTR)s->datos[i].data();
    s->cabecera[i].dwBufferLength = (DWORD)(s->datos[i].size() * sizeof(short));
    if (waveOutPrepareHeader(s->aparato, &s->cabecera[i], sizeof(WAVEHDR)) != MMSYSERR_NOERROR) {
      if (err && err_size) std::snprintf(err, err_size, "no se pudo preparar la salida de sonido");
      waveOutClose(s->aparato);
      delete s;
      return nullptr;
    }
  }
  s->abierta = true;
  return s;
}

extern "C" int srb_audio_output_start(void* ptr, char* err, std::size_t err_size) {
  (void)err; (void)err_size;
  return ptr ? 0 : -1;   // waveOut arranca con el primer bloque
}

extern "C" int srb_audio_output_write(void* ptr, const float* interleaved, unsigned long frames) {
  auto* s = static_cast<SalidaNativa*>(ptr);
  if (!s || !s->abierta || !interleaved || !frames) return -1;
  std::unique_lock<std::mutex> g(s->candado);
  // Se espera a que haya un bloque libre: es la misma espera que hace la placa.
  s->libre.wait_for(g, std::chrono::milliseconds(200), [s] { return s->enVuelo < kBloques; });
  if (s->cerrando) return -1;
  const int cual = s->siguiente;
  const size_t cuantos = (size_t)frames * s->canales;
  if (s->datos[cual].size() < cuantos) s->datos[cual].resize(cuantos, 0);
  short* destino = s->datos[cual].data();
  for (size_t i = 0; i < cuantos; ++i) {
    float v = interleaved[i];
    if (v > 1.0f) v = 1.0f;
    if (v < -1.0f) v = -1.0f;
    destino[i] = (short)(v * 32767.0f);
  }
  s->cabecera[cual].dwBufferLength = (DWORD)(cuantos * sizeof(short));
  ++s->enVuelo;
  s->siguiente = (cual + 1) % kBloques;
  g.unlock();
  if (waveOutWrite(s->aparato, &s->cabecera[cual], sizeof(WAVEHDR)) != MMSYSERR_NOERROR) {
    std::lock_guard<std::mutex> g2(s->candado);
    if (s->enVuelo > 0) --s->enVuelo;
    return kUnderflow;
  }
  return 0;
}

extern "C" int srb_audio_output_active(void* ptr) {
  auto* s = static_cast<SalidaNativa*>(ptr);
  if (!s || !s->abierta) return 0;
  std::lock_guard<std::mutex> g(s->candado);
  return s->enVuelo > 0 ? 1 : 0;
}

extern "C" void srb_audio_output_close(void* ptr, int abort) {
  auto* s = static_cast<SalidaNativa*>(ptr);
  if (!s) return;
  {
    std::lock_guard<std::mutex> g(s->candado);
    s->cerrando = true;
  }
  s->libre.notify_all();
  if (s->aparato) {
    if (abort) waveOutReset(s->aparato);
    else waveOutReset(s->aparato);   // waveOut no tiene drenaje: se corta lo que quedó
    for (int i = 0; i < kBloques; ++i) waveOutUnprepareHeader(s->aparato, &s->cabecera[i], sizeof(WAVEHDR));
    waveOutClose(s->aparato);
    s->aparato = nullptr;
  }
  s->abierta = false;
  delete s;
}

#else  // Linux y demás: sin salida propia. Su reproductor usa el sumidero nulo para pruebas.

extern "C" int srb_audio_default_output() { return -1; }

extern "C" void* srb_audio_output_open(int, double, int, unsigned long, double, int, char* err,
                                       std::size_t err_size) {
  if (err && err_size) std::snprintf(err, err_size, "sin salida de sonido en esta plataforma");
  return nullptr;
}

extern "C" int srb_audio_output_start(void*, char*, std::size_t) { return -1; }
extern "C" int srb_audio_output_write(void*, const float*, unsigned long) { return -1; }
extern "C" int srb_audio_output_active(void*) { return 0; }
extern "C" void srb_audio_output_close(void*, int) {}

#endif

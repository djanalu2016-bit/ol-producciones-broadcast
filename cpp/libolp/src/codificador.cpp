// Codificador MP3.
//
// Dos maneras de tener lame, según cómo se compile:
//   - OLP_CON_LAME: lame compilada adentro (se incluye lame.h y se enlaza libmp3lame.a). Es la
//     forma que usa el panel en Windows, y la que no depende de nada instalado en el equipo.
//   - Sin OLP_CON_LAME: se busca la biblioteca de MP3 del sistema al arrancar (en Linux
//     libmp3lame.so.0; en Windows libmp3lame-0.dll). Si no está, el aire sigue corriendo y lo avisa.
#include <olp/codificador.h>

#include <cmath>
#include <cstring>

#ifdef OLP_CON_LAME
#if defined(__has_include)
#if __has_include(<lame.h>)
#include <lame.h>
#else
#include <lame/lame.h>
#endif
#else
#include <lame.h>
#endif
#else
#ifdef _WIN32
#include <windows.h>
#else
#include <dlfcn.h>
#endif
#endif

namespace olp {
namespace {

const int kCalidad = 2;  // 2 = alta calidad, el mismo criterio que la versión de C#

inline short a16(float v) {
  if (v > 1.0f) v = 1.0f;
  if (v < -1.0f) v = -1.0f;
  float s = v * 32767.0f;
  return (short)(s >= 0 ? s + 0.5f : s - 0.5f);
}

#ifndef OLP_CON_LAME
// Tabla de funciones de la biblioteca del sistema.
struct FuncionesLame {
  void* lib = nullptr;
  void* (*init)(void) = nullptr;
  int (*close)(void*) = nullptr;
  int (*set_in_samplerate)(void*, int) = nullptr;
  int (*set_num_channels)(void*, int) = nullptr;
  int (*set_brate)(void*, int) = nullptr;
  int (*set_mode)(void*, int) = nullptr;
  int (*set_quality)(void*, int) = nullptr;
  int (*set_write_id3tag_automatic)(void*, int) = nullptr;
  int (*init_params)(void*) = nullptr;
  int (*encode_buffer_interleaved)(void*, const short int[], int, unsigned char*, int) = nullptr;
  int (*encode_buffer)(void*, const short int[], const short int[], int, unsigned char*, int) = nullptr;
  int (*encode_flush)(void*, unsigned char*, int) = nullptr;
};

void* abrirBiblioteca(const char* nombre) {
#ifdef _WIN32
  return (void*)LoadLibraryA(nombre);
#else
  return dlopen(nombre, RTLD_NOW);
#endif
}

void* buscarFuncion(void* lib, const char* nombre) {
#ifdef _WIN32
  return (void*)GetProcAddress((HMODULE)lib, nombre);
#else
  return dlsym(lib, nombre);
#endif
}

FuncionesLame* cargarLame(std::string& error) {
  static FuncionesLame f;
  static bool intentado = false;
  static std::string falla;
  if (intentado) {
    if (f.lib == nullptr) error = falla;
    return f.lib ? &f : nullptr;
  }
  intentado = true;
#ifdef _WIN32
  const char* nombres[] = {"libmp3lame-0.dll", "libmp3lame.dll", "lame_enc.dll"};
#else
  const char* nombres[] = {"libmp3lame.so.0", "libmp3lame.so"};
#endif
  for (const char* n : nombres) {
    f.lib = abrirBiblioteca(n);
    if (f.lib) break;
  }
  if (!f.lib) {
    falla = "no está el codificador MP3 (falta la biblioteca de lame)";
    error = falla;
    return nullptr;
  }
  auto sym = [&](const char* n) { return buscarFuncion(f.lib, n); };
  f.init = (decltype(f.init))sym("lame_init");
  f.close = (decltype(f.close))sym("lame_close");
  f.set_in_samplerate = (decltype(f.set_in_samplerate))sym("lame_set_in_samplerate");
  f.set_num_channels = (decltype(f.set_num_channels))sym("lame_set_num_channels");
  f.set_brate = (decltype(f.set_brate))sym("lame_set_brate");
  f.set_mode = (decltype(f.set_mode))sym("lame_set_mode");
  f.set_quality = (decltype(f.set_quality))sym("lame_set_quality");
  f.set_write_id3tag_automatic = (decltype(f.set_write_id3tag_automatic))sym("lame_set_write_id3tag_automatic");
  f.init_params = (decltype(f.init_params))sym("lame_init_params");
  f.encode_buffer_interleaved = (decltype(f.encode_buffer_interleaved))sym("lame_encode_buffer_interleaved");
  f.encode_buffer = (decltype(f.encode_buffer))sym("lame_encode_buffer");
  f.encode_flush = (decltype(f.encode_flush))sym("lame_encode_flush");
  if (!f.init || !f.close || !f.init_params || !f.encode_buffer_interleaved || !f.encode_flush) {
    falla = "la biblioteca de MP3 no tiene las funciones esperadas";
    error = falla;
    f.lib = nullptr;
    return nullptr;
  }
  return &f;
}
#endif  // OLP_CON_LAME

}  // namespace

bool CodificadorMp3::disponible() {
#ifdef OLP_CON_LAME
  return true;
#else
  std::string error;
  return cargarLame(error) != nullptr;
#endif
}

std::string CodificadorMp3::version() {
#ifdef OLP_CON_LAME
  return std::string(get_lame_short_version());
#else
  std::string error;
  if (cargarLame(error) == nullptr) return std::string();
  return "lame (biblioteca del sistema)";
#endif
}

CodificadorMp3::~CodificadorMp3() { cerrar(); }

bool CodificadorMp3::abrir(int frecuencia, int kbps, bool mono, std::string& error) {
  cerrar();
  frecuencia_ = frecuencia > 0 ? frecuencia : 44100;
  mono_ = mono;
  if (kbps < 8) kbps = 8;
  const int canales = mono ? 1 : 2;
  if (frecuencia_ < 8000 || frecuencia_ > 48000) {
    error = "la frecuencia no sirve para MP3: " + std::to_string(frecuencia_);
    return false;
  }

#ifdef OLP_CON_LAME
  lame_global_flags* l = lame_init();
  if (l == nullptr) { error = "no se pudo iniciar el codificador MP3"; return false; }
  lame_set_in_samplerate(l, frecuencia_);
  lame_set_num_channels(l, canales);
  lame_set_mode(l, mono ? MONO : JOINT_STEREO);
  lame_set_brate(l, kbps);
  lame_set_quality(l, kCalidad);
  lame_set_write_id3tag_automatic(l, 0);  // al aire no van etiquetas
  if (lame_init_params(l) < 0) {
    lame_close(l);
    error = "el codificador MP3 rechazó la configuración";
    return false;
  }
  lame_ = (void*)l;
#else
  FuncionesLame* f = cargarLame(error);
  if (f == nullptr) return false;
  void* l = f->init();
  if (l == nullptr) { error = "no se pudo iniciar el codificador MP3"; return false; }
  if (f->set_in_samplerate) f->set_in_samplerate(l, frecuencia_);
  if (f->set_num_channels) f->set_num_channels(l, canales);
  if (f->set_brate) f->set_brate(l, kbps);
  if (f->set_mode) f->set_mode(l, mono ? 3 : 1);  // 3 = mono, 1 = joint stereo
  if (f->set_quality) f->set_quality(l, kCalidad);
  if (f->set_write_id3tag_automatic) f->set_write_id3tag_automatic(l, 0);
  if (f->init_params(l) < 0) {
    f->close(l);
    error = "el codificador MP3 rechazó la configuración";
    return false;
  }
  lame_ = l;
  funciones_ = f;
#endif
  bytes_ = 0;
  return true;
}

void CodificadorMp3::cerrar() {
  if (lame_ == nullptr) return;
#ifdef OLP_CON_LAME
  lame_close((lame_global_flags*)lame_);
#else
  FuncionesLame* f = (FuncionesLame*)funciones_;
  if (f && f->close) f->close(lame_);
#endif
  lame_ = nullptr;
  funciones_ = nullptr;
}

bool CodificadorMp3::escribir(const float* muestras, int cuadros) {
  if (lame_ == nullptr || cuadros <= 0 || muestras == nullptr) return false;
  const int canales = mono_ ? 1 : 2;
  pcm_.resize((size_t)cuadros * (size_t)canales);
  for (int i = 0; i < cuadros * canales; i++) pcm_[(size_t)i] = a16(muestras[i]);
  mp3_.resize((size_t)(1.25 * (double)cuadros * (double)canales) + 7200);
  int n = 0;
#ifdef OLP_CON_LAME
  if (mono_) {
    n = lame_encode_buffer((lame_global_flags*)lame_, pcm_.data(), pcm_.data(), cuadros, mp3_.data(), (int)mp3_.size());
  } else {
    n = lame_encode_buffer_interleaved((lame_global_flags*)lame_, pcm_.data(), cuadros, mp3_.data(), (int)mp3_.size());
  }
#else
  FuncionesLame* f = (FuncionesLame*)funciones_;
  if (mono_) {
    if (!f->encode_buffer) return false;
    n = f->encode_buffer(lame_, pcm_.data(), pcm_.data(), cuadros, mp3_.data(), (int)mp3_.size());
  } else {
    n = f->encode_buffer_interleaved(lame_, pcm_.data(), cuadros, mp3_.data(), (int)mp3_.size());
  }
#endif
  if (n < 0) return false;
  if (n > 0) {
    bytes_ += n;
    if (salida_) salida_(mp3_.data(), n);
  }
  return true;
}

void CodificadorMp3::terminar() {
  if (lame_ == nullptr) return;
  mp3_.resize(7200);
  int n = 0;
#ifdef OLP_CON_LAME
  n = lame_encode_flush((lame_global_flags*)lame_, mp3_.data(), (int)mp3_.size());
#else
  FuncionesLame* f = (FuncionesLame*)funciones_;
  n = f->encode_flush(lame_, mp3_.data(), (int)mp3_.size());
#endif
  if (n > 0) {
    bytes_ += n;
    if (salida_) salida_(mp3_.data(), n);
  }
}

}  // namespace olp

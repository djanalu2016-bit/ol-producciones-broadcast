// Codificador MP3 (libmp3lame cargada con dlopen).
// No exige tener las cabeceras de LAME al compilar: solo la biblioteca al correr.
#include <olp/codificador.h>

#include <cmath>
#include <cstring>

#ifndef _WIN32
#include <dlfcn.h>
#endif

namespace olp {

#ifdef _WIN32

CodificadorMp3::~CodificadorMp3() { cerrar(); }
bool CodificadorMp3::abrir(int, int, bool, std::string& error) {
  error = "el codificador MP3 para Windows todavía no está hecho";
  return false;
}
void CodificadorMp3::cerrar() {}
bool CodificadorMp3::escribir(const float*, int) { return false; }
void CodificadorMp3::terminar() {}

#else

namespace {

const int kModoJointStereo = 1;
const int kModoMono = 3;
const int kCalidad = 2;  // 2 = alta calidad, la misma que usa la versión de C#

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

FuncionesLame* cargarLame(std::string& error) {
  static FuncionesLame f;
  static bool intentado = false;
  static std::string falla;
  if (intentado) {
    if (f.lib == nullptr) error = falla;
    return f.lib ? &f : nullptr;
  }
  intentado = true;
  const char* nombres[] = {"libmp3lame.so.0", "libmp3lame.so"};
  for (const char* n : nombres) {
    f.lib = dlopen(n, RTLD_NOW);
    if (f.lib) break;
  }
  if (!f.lib) {
    falla = "no está instalado el codificador MP3 (libmp3lame)";
    error = falla;
    return nullptr;
  }
  auto sym = [&](const char* n) { return dlsym(f.lib, n); };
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
    dlclose(f.lib);
    f.lib = nullptr;
    return nullptr;
  }
  return &f;
}

inline short a16(float v) {
  if (v > 1.0f) v = 1.0f;
  if (v < -1.0f) v = -1.0f;
  float s = v * 32767.0f;
  return (short)(s >= 0 ? s + 0.5f : s - 0.5f);
}

}  // namespace

CodificadorMp3::~CodificadorMp3() { cerrar(); }

bool CodificadorMp3::abrir(int frecuencia, int kbps, bool mono, std::string& error) {
  cerrar();
  frecuencia_ = frecuencia > 0 ? frecuencia : 44100;
  mono_ = mono;
  if (kbps < 8) kbps = 8;
  FuncionesLame* f = cargarLame(error);
  if (!f) return false;
  void* lame = f->init();
  if (!lame) { error = "no se pudo iniciar el codificador MP3"; return false; }
  if (f->set_in_samplerate) f->set_in_samplerate(lame, frecuencia_);
  if (f->set_num_channels) f->set_num_channels(lame, mono ? 1 : 2);
  if (f->set_brate) f->set_brate(lame, kbps);
  if (f->set_mode) f->set_mode(lame, mono ? kModoMono : kModoJointStereo);
  if (f->set_quality) f->set_quality(lame, kCalidad);
  if (f->set_write_id3tag_automatic) f->set_write_id3tag_automatic(lame, 0);  // al aire no van etiquetas
  if (f->init_params(lame) < 0) {
    f->close(lame);
    error = "el codificador MP3 rechazó la configuración";
    return false;
  }
  lame_ = lame;
  funciones_ = f;
  bytes_ = 0;
  return true;
}

void CodificadorMp3::cerrar() {
  if (!lame_) return;
  FuncionesLame* f = (FuncionesLame*)funciones_;
  if (f && f->close) f->close((void*)lame_);
  lame_ = nullptr;
  funciones_ = nullptr;
}

bool CodificadorMp3::escribir(const float* muestras, int cuadros) {
  if (!lame_ || cuadros <= 0 || !muestras) return false;
  FuncionesLame* f = (FuncionesLame*)funciones_;
  int canales = mono_ ? 1 : 2;
  pcm_.resize((size_t)cuadros * (size_t)canales);
  for (int i = 0; i < cuadros * canales; i++) pcm_[(size_t)i] = a16(muestras[i]);
  mp3_.resize((size_t)(1.25 * (double)cuadros * (double)canales) + 7200);
  int n;
  if (mono_) {
    if (!f->encode_buffer) return false;
    n = f->encode_buffer((void*)lame_, pcm_.data(), pcm_.data(), cuadros, mp3_.data(), (int)mp3_.size());
  } else {
    n = f->encode_buffer_interleaved((void*)lame_, pcm_.data(), cuadros, mp3_.data(), (int)mp3_.size());
  }
  if (n < 0) return false;
  if (n > 0) {
    bytes_ += n;
    if (salida_) salida_(mp3_.data(), n);
  }
  return true;
}

void CodificadorMp3::terminar() {
  if (!lame_) return;
  FuncionesLame* f = (FuncionesLame*)funciones_;
  mp3_.resize(7200);
  int n = f->encode_flush((void*)lame_, mp3_.data(), (int)mp3_.size());
  if (n > 0) {
    bytes_ += n;
    if (salida_) salida_(mp3_.data(), n);
  }
}

#endif  // _WIN32

}  // namespace olp

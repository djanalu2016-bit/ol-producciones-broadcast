// Lectura de archivos de audio: WAV, MP3 y OGG Vorbis.
// Todo se entrega en el formato del motor: estéreo entrelazado a 44100 Hz.
// Los decodificadores de MP3 (minimp3) y OGG (stb_vorbis) son de dominio público y van incluidos
// en third_party: el programa no depende de nada instalado en el equipo.
#include <olp/decodificador.h>

#include <cmath>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

extern "C" {
float* olp_mp3_decodificar(const unsigned char* datos, int largo, int* canales, int* hz, long* marcos,
                           char* error, int largoError);
void olp_mp3_liberar(float* datos);
float* olp_ogg_decodificar(const unsigned char* datos, int largo, int* canales, int* hz, long* marcos,
                           char* error, int largoError);
void olp_ogg_liberar(float* datos);
}

namespace olp {
namespace {

unsigned lee16(const unsigned char* p) { return (unsigned)p[0] | ((unsigned)p[1] << 8); }
unsigned lee32(const unsigned char* p) { return (unsigned)p[0] | ((unsigned)p[1] << 8) | ((unsigned)p[2] << 16) | ((unsigned)p[3] << 24); }

// --- WAV ---
bool leerWavPcm(const std::vector<unsigned char>& b, std::vector<float>& datos, std::string& error,
                int* hz, int* canales) {
  if (b.size() < 44 || std::memcmp(b.data(), "RIFF", 4) != 0 || std::memcmp(b.data() + 8, "WAVE", 4) != 0) {
    error = "no es WAV";
    return false;
  }
  size_t pos = 12;
  int formato = 0, can = 0, bits = 0;
  unsigned tasa = 0;
  const unsigned char* audio = nullptr;
  size_t audioBytes = 0;
  while (pos + 8 <= b.size()) {
    const unsigned char* c = b.data() + pos;
    unsigned tam = lee32(c + 4);
    if (std::memcmp(c, "fmt ", 4) == 0 && tam >= 16 && pos + 8 + 16 <= b.size()) {
      const unsigned char* f = c + 8;
      formato = (int)lee16(f);
      can = (int)lee16(f + 2);
      tasa = lee32(f + 4);
      bits = (int)lee16(f + 14);
      // WAVE_FORMAT_EXTENSIBLE (0xFFFE): el formato real está en los primeros bytes del GUID.
      if (formato == 0xFFFE && tam >= 40) formato = (int)lee16(f + 24);
    } else if (std::memcmp(c, "data", 4) == 0) {
      audio = c + 8;
      audioBytes = tam;
      if (pos + 8 + audioBytes > b.size()) audioBytes = b.size() - (pos + 8);
    }
    pos += 8 + (size_t)tam + (tam & 1);
  }
  if (!audio || can <= 0 || tasa == 0 || bits == 0) { error = "WAV incompleto"; return false; }
  if (formato != 1 && formato != 3) { error = "WAV comprimido (solo PCM o float)"; return false; }
  if (can != 1 && can != 2) { error = "solo mono o estéreo"; return false; }
  int bytesPorMuestra = bits / 8;
  if (formato == 1 && bytesPorMuestra != 2 && bytesPorMuestra != 3 && bytesPorMuestra != 4) {
    error = "PCM de 16, 24 o 32 bits";
    return false;
  }
  if (formato == 3 && bits != 32) { error = "float solo de 32 bits"; return false; }
  size_t marcos = audioBytes / ((size_t)bytesPorMuestra * (size_t)can);
  datos.resize(marcos * (size_t)can);
  for (size_t i = 0; i < marcos; i++) {
    float v[2] = {0.0f, 0.0f};
    for (int c = 0; c < can; c++) {
      const unsigned char* m = audio + (i * (size_t)can + (size_t)c) * (size_t)bytesPorMuestra;
      float x = 0.0f;
      if (formato == 3) {
        float f;
        std::memcpy(&f, m, 4);
        x = f;
      } else if (bytesPorMuestra == 2) {
        int16_t s;
        std::memcpy(&s, m, 2);
        x = s / 32768.0f;
      } else if (bytesPorMuestra == 3) {
        int32_t s = (int32_t)((unsigned)m[0] << 8 | (unsigned)m[1] << 16 | (unsigned)m[2] << 24);
        x = (float)(s >> 8) / 8388608.0f;
      } else {
        int32_t s;
        std::memcpy(&s, m, 4);
        x = (float)((double)s / 2147483648.0);
      }
      v[c] = x;
    }
    for (int c = 0; c < can; c++) datos[i * (size_t)can + (size_t)c] = v[c];
  }
  *hz = (int)tasa;
  *canales = can;
  return true;
}

// --- Conversión a estéreo 44100 ---
// Deja el audio en estéreo. Los archivos con más de dos canales se toman por los dos primeros.
void aEstereo(const float* entrada, long marcos, int canales, std::vector<float>& salida) {
  salida.resize((size_t)marcos * 2);
  for (long i = 0; i < marcos; i++) {
    float l = entrada[i * canales];
    float r = canales >= 2 ? entrada[i * canales + 1] : l;
    salida[(size_t)i * 2] = l;
    salida[(size_t)i * 2 + 1] = r;
  }
}

// Remuestreo por interpolación cúbica (Hermite). Los archivos que ya están a 44100 no se tocan.
void remuestrear(const std::vector<float>& entrada, int hzEntrada, std::vector<float>& salida) {
  if (hzEntrada == kFrecuenciaAire || hzEntrada <= 0) { salida = entrada; return; }
  long marcosEntrada = (long)(entrada.size() / 2);
  double relacion = (double)hzEntrada / (double)kFrecuenciaAire;
  long marcosSalida = (long)((double)marcosEntrada / relacion);
  if (marcosSalida < 1) { salida.clear(); return; }
  salida.resize((size_t)marcosSalida * 2);
  auto muestra = [&](long marco, int canal) -> float {
    if (marco < 0) marco = 0;
    if (marco >= marcosEntrada) marco = marcosEntrada - 1;
    return entrada[(size_t)marco * 2 + (size_t)canal];
  };
  for (long i = 0; i < marcosSalida; i++) {
    double x = (double)i * relacion;
    long i1 = (long)x;
    double t = x - (double)i1;
    for (int c = 0; c < 2; c++) {
      float p0 = muestra(i1 - 1, c), p1 = muestra(i1, c), p2 = muestra(i1 + 1, c), p3 = muestra(i1 + 2, c);
      // Catmull-Rom
      double a = -0.5 * p0 + 1.5 * p1 - 1.5 * p2 + 0.5 * p3;
      double bb = p0 - 2.5 * p1 + 2.0 * p2 - 0.5 * p3;
      double cc = -0.5 * p0 + 0.5 * p2;
      double v = ((a * t + bb) * t + cc) * t + p1;
      if (v > 1.0) v = 1.0;
      if (v < -1.0) v = -1.0;
      salida[(size_t)i * 2 + (size_t)c] = (float)v;
    }
  }
}

bool leerArchivo(const std::string& ruta, std::vector<unsigned char>& bytes, std::string& error) {
  std::ifstream f(ruta, std::ios::binary);
  if (!f) { error = "no se pudo abrir"; return false; }
  bytes.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
  if (bytes.size() < 4) { error = "archivo vacío"; return false; }
  return true;
}

}  // namespace

bool cargarAudio(const std::string& ruta, std::vector<float>& datos, std::string& error,
                 std::string* formato, int* hzOriginal, int* canalesOriginal) {
  std::vector<unsigned char> bytes;
  if (!leerArchivo(ruta, bytes, error)) return false;

  std::vector<float> crudo;
  int hz = 0, canales = 0;
  std::string clase;
  char motivo[256] = {0};

  if (bytes.size() > 12 && std::memcmp(bytes.data(), "RIFF", 4) == 0 && std::memcmp(bytes.data() + 8, "WAVE", 4) == 0) {
    clase = "WAV";
    if (!leerWavPcm(bytes, crudo, error, &hz, &canales)) return false;
  } else if (bytes.size() > 4 && std::memcmp(bytes.data(), "OggS", 4) == 0) {
    clase = "OGG";
    long marcos = 0;
    float* p = olp_ogg_decodificar(bytes.data(), (int)bytes.size(), &canales, &hz, &marcos, motivo, (int)sizeof motivo);
    if (!p) { error = motivo[0] ? motivo : "OGG no válido"; return false; }
    crudo.assign(p, p + (size_t)marcos * (size_t)canales);
    olp_ogg_liberar(p);
  } else if (std::memcmp(bytes.data(), "ID3", 3) == 0 || (bytes.size() > 2 && bytes[0] == 0xFF && (bytes[1] & 0xE0) == 0xE0)) {
    clase = "MP3";
    long marcos = 0;
    float* p = olp_mp3_decodificar(bytes.data(), (int)bytes.size(), &canales, &hz, &marcos, motivo, (int)sizeof motivo);
    if (!p) { error = motivo[0] ? motivo : "MP3 no válido"; return false; }
    crudo.assign(p, p + (size_t)marcos * (size_t)canales);
    olp_mp3_liberar(p);
  } else {
    error = "formato no reconocido (se leen WAV, MP3 y OGG)";
    return false;
  }

  if (crudo.empty() || canales <= 0 || hz <= 0) { error = "el archivo no tiene audio"; return false; }
  if (formato) *formato = clase;
  if (hzOriginal) *hzOriginal = hz;
  if (canalesOriginal) *canalesOriginal = canales;

  std::vector<float> estereo;
  aEstereo(crudo.data(), (long)(crudo.size() / (size_t)canales), canales, estereo);
  remuestrear(estereo, hz, datos);
  if (datos.empty()) { error = "quedó sin muestras"; return false; }
  return true;
}

bool cargarAudio(const std::string& ruta, std::vector<float>& datos, std::string& error) {
  return cargarAudio(ruta, datos, error, nullptr, nullptr, nullptr);
}

}  // namespace olp

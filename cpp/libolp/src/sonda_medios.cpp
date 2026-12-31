#include <olp/sonda_medios.h>

#include <cstddef>
#include <cstdio>
#include <vector>

namespace olp {
namespace {
extern "C" {
int srb_media_duration(const char* path, double* seconds);
int srb_dir_list(const char* dir, const char* exts, char* buf, std::size_t cap, std::size_t* needed);
}
}  // namespace

namespace {
// Cuando el MP3 no trae cabecera Xing/Info/VBRI (por ejemplo una grabación en curso), la duración
// se estima con el primer cuadro: sirve para cualquier archivo de bitrate fijo.
bool duracionMp3PorBitrate(const std::string& ruta, double& segundos) {
  FILE* f = fopen(ruta.c_str(), "rb");
  if (!f) return false;
  std::vector<unsigned char> cabecera(64 * 1024);
  size_t leidos = fread(cabecera.data(), 1, cabecera.size(), f);
  fseek(f, 0, SEEK_END);
  long largo = ftell(f);
  fclose(f);
  if (leidos < 4 || largo <= 0) return false;
  size_t i = 0;
  if (leidos > 10 && cabecera[0] == 'I' && cabecera[1] == 'D' && cabecera[2] == '3') {
    size_t etiqueta = ((size_t)cabecera[6] << 21) | ((size_t)cabecera[7] << 14) |
                      ((size_t)cabecera[8] << 7) | (size_t)cabecera[9];
    i = 10 + etiqueta;
  }
  static const int kbpsPorIndice[16] = {0, 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320, 0};
  static const int kFrecuencias[4] = {44100, 48000, 32000, 0};
  for (; i + 4 <= leidos; i++) {
    if (cabecera[i] != 0xFF || (cabecera[i + 1] & 0xE0) != 0xE0) continue;
    int version = (cabecera[i + 1] >> 3) & 3;      // 3 = MPEG1
    int capa = (cabecera[i + 1] >> 1) & 3;         // 1 = capa III
    int indiceBitrate = (cabecera[i + 2] >> 4) & 15;
    int indiceFrecuencia = (cabecera[i + 2] >> 2) & 3;
    if (version != 3 || capa != 1) continue;
    int kbps = kbpsPorIndice[indiceBitrate];
    int frecuencia = kFrecuencias[indiceFrecuencia];
    if (kbps <= 0 || frecuencia <= 0) continue;
    double bytes = (double)(largo - (long)i);
    segundos = bytes * 8.0 / (kbps * 1000.0);
    return segundos > 0.0;
  }
  return false;
}
}  // namespace

bool duracionDeAudio(const std::string& ruta, double& segundos) {
  double valor = 0.0;
  if (srb_media_duration(ruta.c_str(), &valor) == 1 && valor > 0.0) {
    segundos = valor;
    return true;
  }
  return duracionMp3PorBitrate(ruta, segundos);
}

std::vector<std::string> archivosDeCarpeta(const std::string& carpeta,
                                           const std::vector<std::string>& extensiones) {
  std::string exts;
  for (const std::string& e : extensiones) {
    if (!exts.empty()) exts.push_back('\n');
    exts += e;
  }
  std::vector<std::string> nombres;
  std::size_t necesario = 0;
  int cuantos = srb_dir_list(carpeta.c_str(), exts.c_str(), nullptr, 0, &necesario);
  if (cuantos <= 0 || necesario == 0) return nombres;
  std::string buffer(necesario + 1, '\0');
  cuantos = srb_dir_list(carpeta.c_str(), exts.c_str(), &buffer[0], buffer.size(), &necesario);
  if (cuantos <= 0) return nombres;
  // La lista viene terminada en cero: lo que sigue no es parte del último nombre.
  std::size_t cero = buffer.find('\0');
  if (cero != std::string::npos) buffer.resize(cero);
  std::size_t inicio = 0;
  while (inicio < buffer.size()) {
    std::size_t fin = buffer.find('\n', inicio);
    if (fin == std::string::npos) fin = buffer.size();
    if (fin > inicio) nombres.push_back(buffer.substr(inicio, fin - inicio));
    inicio = fin + 1;
  }
  return nombres;
}

}  // namespace olp

#include <olp/lector_flujo.h>
#include <algorithm>
#include <cstring>

namespace olp {
namespace {

// Tablas de MPEG 1/2/2.5 capa III: bits por segundo y frecuencia, para saber cuánto mide un marco.
const int kBitrateV1L3[16] = {0, 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320, 0};
const int kBitrateV2L3[16] = {0, 8, 16, 24, 32, 40, 48, 56, 64, 80, 96, 112, 128, 144, 160, 0};
// MPEG1, MPEG2 y MPEG2.5 tienen cada uno sus tres frecuencias válidas.
const int kFrecuencia[3][3] = {{44100, 48000, 32000}, {22050, 24000, 16000}, {11025, 12000, 8000}};

// Devuelve el largo del marco si en 'p' empieza uno válido; 0 si no.
int largoDeMarco(const unsigned char* p, size_t disponibles)
{
  if (disponibles < 4) return 0;
  if (p[0] != 0xFF || (p[1] & 0xE0) != 0xE0) return 0;
  const int version = (p[1] >> 3) & 3;      // 3 = MPEG1, 2 = MPEG2, 0 = MPEG2.5
  const int capa = (p[1] >> 1) & 3;         // 1 = capa III
  if (capa != 1 || version == 1) return 0;
  const int bitrateIdx = (p[2] >> 4) & 0xF;
  const int frecIdx = (p[2] >> 2) & 3;
  const int relleno = (p[2] >> 1) & 1;
  const int canales = (p[3] >> 6) & 3;      // 3 = un solo canal
  if (bitrateIdx == 0 || bitrateIdx == 15 || frecIdx == 3) return 0;
  const int kbps = (version == 3 ? kBitrateV1L3[bitrateIdx] : kBitrateV2L3[bitrateIdx]) * 1000;
  const int fila = (version == 3) ? 0 : (version == 2 ? 1 : 2);
  const int hz = kFrecuencia[fila][frecIdx];
  if (kbps <= 0 || hz <= 0) return 0;
  (void)canales;
  // En long long, que el producto no se pase de 32 bits.
  const long long largo = (long long)(version == 3 ? 144 : 72) * kbps / hz + relleno;
  return (int)largo;
}

// Saca el título de un bloque de metadatos ICY: StreamTitle='...';
void leerTitulo(const std::string& bloque, std::string& titulo)
{
  const std::string marca = "StreamTitle='";
  size_t i = bloque.find(marca);
  if (i == std::string::npos) return;
  i += marca.size();
  size_t fin = bloque.find("';", i);
  if (fin == std::string::npos) fin = bloque.find('\0', i);
  if (fin == std::string::npos) fin = bloque.size();
  titulo = bloque.substr(i, fin - i);
}

}  // namespace

void LectorFlujo::reiniciar()
{
  buf_.clear();
  cabeceras_ = false;
  metaint_ = 0;
  paraMetadatos_ = 0;
  faltanMeta_ = 0;
  titulo_.clear();
}

void LectorFlujo::agregar(const unsigned char* datos, size_t n)
{
  if (!datos || n == 0) return;
  buf_.insert(buf_.end(), datos, datos + n);
}

bool LectorFlujo::sacarCabeceras()
{
  static const char* fin = "\r\n\r\n";
  std::string texto(buf_.begin(), buf_.end());
  size_t pos = texto.find(fin);
  if (pos == std::string::npos) {
    // Si la respuesta no trae cabeceras (algunas emisoras arrancan directo con el audio),
    // se corta cuando ya hay audio de sobra: no se puede esperar para siempre.
    return buf_.size() < 4096;
  }
  const std::string cabecera = texto.substr(0, pos);
  const std::string minus = [&] { std::string m; m.reserve(cabecera.size());
                                  for (char c : cabecera) m.push_back((char)tolower((unsigned char)c));
                                  return m; }();
  size_t i = minus.find("icy-metaint:");
  if (i != std::string::npos) {
    i += 12;
    while (i < minus.size() && (minus[i] == ' ' || minus[i] == '\t')) i++;
    metaint_ = atoi(minus.c_str() + i);
    if (metaint_ < 0 || metaint_ > 1024 * 1024) metaint_ = 0;
  }
  paraMetadatos_ = metaint_;
  buf_.erase(buf_.begin(), buf_.begin() + (long)(pos + 4));
  cabeceras_ = true;
  return true;
}

void LectorFlujo::consumirMetadatos()
{
  // Formato: un byte que dice cuántos bloques de 16 bytes vienen; después, esos bytes.
  if (faltanMeta_ == 0) {
    if (buf_.empty()) return;
    faltanMeta_ = (int)buf_[0] * 16;
    buf_.erase(buf_.begin());
    if (faltanMeta_ == 0) { paraMetadatos_ = metaint_; return; }
  }
  const size_t tomo = std::min<size_t>((size_t)faltanMeta_, buf_.size());
  if (tomo > 0) {
    std::string bloque((const char*)buf_.data(), tomo);
    leerTitulo(bloque, titulo_);
    buf_.erase(buf_.begin(), buf_.begin() + (long)tomo);
    faltanMeta_ -= (int)tomo;
  }
  if (faltanMeta_ == 0) paraMetadatos_ = metaint_;
}

bool LectorFlujo::siguienteMarco(std::vector<unsigned char>& marco)
{
  for (;;) {
    if (!cabeceras_) {
      if (sacarCabeceras()) continue;
      return false;  // faltan cabeceras todavía
    }
    if (metaint_ > 0) {
      if (faltanMeta_ > 0) { consumirMetadatos(); if (faltanMeta_ > 0) return false; }
      else if (paraMetadatos_ <= 0) { consumirMetadatos(); if (faltanMeta_ > 0) return false; }
    }
    if (buf_.size() < 4) return false;
    // Buscar el comienzo de un marco.
    size_t i = 0;
    while (i + 4 <= buf_.size() && largoDeMarco(buf_.data() + i, buf_.size() - i) == 0) i++;
    if (i > 0) { buf_.erase(buf_.begin(), buf_.begin() + (long)i); }
    if (buf_.size() < 4) return false;
    const int largo = largoDeMarco(buf_.data(), buf_.size());
    if (largo <= 0) { buf_.erase(buf_.begin()); continue; }
    if ((size_t)largo > buf_.size()) return false;  // todavía no llegó entero
    // Si hay metadatos, el marco se corta justo antes del bloque.
    if (metaint_ > 0 && paraMetadatos_ < largo) {
      const int audio = paraMetadatos_;
      marco.assign(buf_.begin(), buf_.begin() + audio);
      buf_.erase(buf_.begin(), buf_.begin() + audio);
      paraMetadatos_ = 0;
      if (audio > 0) return true;
      continue;
    }
    marco.assign(buf_.begin(), buf_.begin() + largo);
    buf_.erase(buf_.begin(), buf_.begin() + largo);
    if (metaint_ > 0) paraMetadatos_ -= largo;
    return true;
  }
}

}  // namespace olp

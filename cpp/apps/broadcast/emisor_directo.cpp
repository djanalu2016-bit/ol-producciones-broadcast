#include "emisor_directo.h"

#include <chrono>
#include <cstdio>
#include <vector>

namespace olpb {

EmisorDirecto::~EmisorDirecto() { detener(); }

bool EmisorDirecto::iniciar(const EmisorDirectoCfg& cfg, Copiar copiar, Aviso aviso, std::string& error) {
  detener();
  copiar_ = std::move(copiar);
  if (!cfg.usar) return true;
  if (cfg.usuario.empty() || cfg.clave.empty()) {
    error = "falta el usuario o la clave de los receptores";
    return false;
  }
  if (cfg.bitrates.empty()) {
    error = "no hay ningún bitrate para publicar";
    return false;
  }
  if (!olp::CodificadorMp3::disponible()) {
    error = "no está el codificador MP3";
    return false;
  }
  bitrates_ = cfg.bitrates;
  for (int kbps : bitrates_) {
    auto c = std::make_unique<olp::CodificadorMp3>();
    if (!c->abrir(frecuencia_, kbps, false, error)) return false;
    const int tasa = kbps;
    c->alSalir([this, tasa](const unsigned char* datos, int cuantos) {
      servidor_.publicar(tasa, datos, (size_t)cuantos);
    });
    codificadores_.push_back(std::move(c));
  }
  olp::ServidorDirectoCfg scfg;
  scfg.usar = true;
  scfg.puerto = cfg.puerto;
  scfg.certRuta = cfg.certRuta;
  scfg.claveRuta = cfg.claveRuta;
  const std::string usuario = cfg.usuario, clave = cfg.clave;
  if (!servidor_.iniciar(
          scfg,
          [usuario, clave](const std::string& u, const std::string& c, int kbps) {
            if (u != usuario || c != clave) return false;
            return kbps > 0 && kbps <= 320;
          },
          aviso, error))
    return false;
  puerto_ = cfg.puerto;
  andando_ = true;
  trabajador_ = std::thread([this] { hilo(); });
  return true;
}

void EmisorDirecto::hilo() {
  const int fotogramas = frecuencia_ / 10;   // bloques de 100 ms
  std::vector<float> bloque((size_t)fotogramas * 2);
  while (andando_) {
    int hay = copiar_ ? copiar_(bloque.data(), fotogramas) : 0;
    if (hay <= 0) {
      std::this_thread::sleep_for(std::chrono::milliseconds(10));
      continue;
    }
    for (auto& c : codificadores_) c->escribir(bloque.data(), hay);
  }
  for (auto& c : codificadores_) c->terminar();
}

void EmisorDirecto::detener() {
  if (!andando_.exchange(false)) {
    if (trabajador_.joinable()) trabajador_.join();
    servidor_.detener();
    codificadores_.clear();
    puerto_ = 0;
    return;
  }
  if (trabajador_.joinable()) trabajador_.join();
  servidor_.detener();
  codificadores_.clear();
  puerto_ = 0;
}

std::vector<olp::ClienteDirecto> EmisorDirecto::clientes() const { return servidor_.clientes(); }

}  // namespace olpb

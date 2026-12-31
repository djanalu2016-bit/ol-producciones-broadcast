// Publica el aire a los receptores por el servidor directo de audio remoto.
// Toma la copia del audio que entrega el motor, la codifica en MP3 a cada bitrate y la publica:
// cada receptor recibe sólo el bitrate que pidió.
#pragma once

#include <olp/codificador.h>
#include <olp/servidor_directo.h>

#include <atomic>
#include <functional>
#include <memory>
#include <string>
#include <thread>
#include <vector>

namespace olpb {

struct EmisorDirectoCfg {
  bool usar = false;
  int puerto = 9000;
  std::string certRuta, claveRuta;   // vacíos: sin TLS
  std::string usuario, clave;        // lo que usan los receptores para entrar
  std::vector<int> bitrates{64, 96, 128};
};

class EmisorDirecto {
 public:
  using Aviso = std::function<void(const std::string&)>;
  // Saca del motor hasta 'fotogramas' estéreo. Devuelve cuántos entregó.
  using Copiar = std::function<int(float*, int)>;

  ~EmisorDirecto();
  bool iniciar(const EmisorDirectoCfg& cfg, Copiar copiar, Aviso aviso, std::string& error);
  void detener();
  bool andando() const { return andando_; }
  int puerto() const { return puerto_; }
  std::vector<olp::ClienteDirecto> clientes() const;

 private:
  void hilo();
  olp::ServidorDirecto servidor_;
  std::vector<std::unique_ptr<olp::CodificadorMp3>> codificadores_;
  std::vector<int> bitrates_;
  Copiar copiar_;
  std::thread trabajador_;
  std::atomic<bool> andando_{false};
  int puerto_ = 0;
  int frecuencia_ = 44100;
};

}  // namespace olpb

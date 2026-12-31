#pragma once
// Receptor directo de audio remoto: el otro lado del servidor directo.
//
// Abre la conexión con la estación, se identifica con usuario y clave, pide el bitrate y recibe
// los paquetes de audio. Los paquetes de reloj de la cadena no se entregan como audio: se usan
// para saber cuánto está desfasado el receptor respecto de la estación.
#include <atomic>
#include <functional>
#include <memory>
#include <string>

namespace olp {

struct ReceptorDirectoCfg {
  std::string servidor;
  int puerto = 9000;
  std::string usuario, clave;
  int kbps = 96;
  bool pedirReloj = true;
  bool sinTls = true;   // el servidor directo sin TLS; con TLS, la variante se agrega aparte
};

class ReceptorDirecto {
 public:
  // Cada paquete de audio que llega.
  using AlRecibir = std::function<void(const unsigned char* datos, size_t cuantos)>;
  using Aviso = std::function<void(const std::string&)>;

  ReceptorDirecto();
  ~ReceptorDirecto();
  ReceptorDirecto(const ReceptorDirecto&) = delete;
  ReceptorDirecto& operator=(const ReceptorDirecto&) = delete;

  bool conectar(const ReceptorDirectoCfg& cfg, AlRecibir alRecibir, Aviso aviso, std::string& error);
  void desconectar();

  bool conectado() const;
  // Cuánto va el reloj de la estación respecto de esta máquina, en microsegundos. Cero si no hay.
  long long desfaseMicrosegundos() const;
  std::string estado() const;

 private:
  class Privado;
  std::unique_ptr<Privado> p_;
};

}  // namespace olp

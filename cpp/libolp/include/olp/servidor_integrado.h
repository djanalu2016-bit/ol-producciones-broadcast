#pragma once
// Servidor integrado Icecast/Shoutcast: la radio emite sin depender de un servidor de afuera. Los
// oyentes entran por HTTP a esta misma máquina, con metadatos ICY, autenticación por punto de
// montaje, límite de oyentes y la página /status-json.xsl. Es el mismo servidor del motor de
// Servicios de Radio, envuelto en una clase para usarlo desde el motor de aire.
#include <cstddef>
#include <string>

namespace olp {

struct MontajeIntegrado {
  std::string puntoDeMontaje = "/stream";
  std::string codec = "MP3";            // lo que se le dice al oyente en la cabecera
  std::string nombre, genero;
  int kbps = 128;
  int maxOyentes = 100;                 // 0 es sin límite
  bool exigirClave = false;
  std::string usuarios;                 // "usuario<TAB>clave" por línea, si se exige clave
};

class ServidorIntegrado {
 public:
  ServidorIntegrado();
  ~ServidorIntegrado();
  ServidorIntegrado(const ServidorIntegrado&) = delete;
  ServidorIntegrado& operator=(const ServidorIntegrado&) = delete;

  bool abrir(const std::string& direccion, unsigned puerto);
  bool registrar(const MontajeIntegrado& m);
  bool quitar(const std::string& puntoDeMontaje);
  bool arrancar();
  void detener();
  unsigned puerto() const;
  bool andando() const;
  // Publica el audio ya codificado en el punto de montaje.
  bool publicar(const std::string& puntoDeMontaje, const unsigned char* datos, size_t cuantos);
  int oyentes(const std::string& puntoDeMontaje) const;
  bool titulo(const std::string& puntoDeMontaje, const std::string& texto);
  std::string estadoJson() const;

 private:
  void* servidor_ = nullptr;
};

}  // namespace olp

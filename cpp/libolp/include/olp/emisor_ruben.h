#pragma once
// Emisor de aire con el transporte de Servicios de Radio: su sesión de encoder, su cola y su
// reconexión. El MP3 lo sigue haciendo nuestro codificador (LAME); acá solo viaja.
// Todo el trabajo de red ocurre fuera del bucle de aire: enviar() solo encola.
#include <memory>
#include <string>

namespace olp {

struct EmisorRubenCfg {
  bool shoutcast = false;
  std::string servidor;                 // host o IP, sin puerto
  int puerto = 8000;
  std::string usuario = "source";
  std::string clave;
  std::string montaje = "/live";
  std::string nombre = "Ol Producciones";
  std::string tipoDeAudio = "audio/mpeg";
  int kbps = 128;
  int frecuencia = 44100;
  int canales = 2;
  unsigned esperaConexionMs = 8000;     // cuánto esperar a que el servidor conteste
  unsigned esperaEnvioMs = 10000;       // cuánto esperar a que el servidor reciba
};

class EmisorRuben {
 public:
  struct Nucleo;   // estado compartido con los hilos; opaco fuera de emisor_ruben.cpp

  EmisorRuben();
  ~EmisorRuben();
  EmisorRuben(const EmisorRuben&) = delete;
  EmisorRuben& operator=(const EmisorRuben&) = delete;

  // Abre la sesión y arranca el bombeo. Devuelve false con el motivo si el servidor no aceptó.
  bool abrir(const EmisorRubenCfg& cfg, std::string& error);
  void cerrar();

  bool abierto() const;
  bool conectado() const;
  // true una sola vez después de que se cortó: el gestor lo usa para reconectar.
  bool seCayo();
  std::string motivo() const;

  // Entrega el MP3 ya codificado. Nunca bloquea el bucle de aire.
  void enviar(const unsigned char* datos, std::size_t cuantos);

  // Manda el título que suena. Va en su propio hilo: no frena a nadie.
  void actualizarMetadata(const std::string& titulo);

  long bytesEnviados() const;
  long bloquesDescartados() const;      // lo que no entró por falta de lugar

 private:
  std::shared_ptr<Nucleo> nucleo_;
};

}  // namespace olp

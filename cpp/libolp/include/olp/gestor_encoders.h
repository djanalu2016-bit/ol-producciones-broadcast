#pragma once
// La lista de encoders de la pestaña Encoders, con el transporte y la reconexión de Servicios de
// Radio: todos emiten a la vez, cada uno con su propio MP3 de nuestro LAME, y el que se cae se
// vuelve a conectar solo cada 10 segundos (salvo que lo hayan desconectado a mano).
#include <atomic>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include <olp/config.h>

namespace olp {

enum class EstadoEncoder { Desconectado, Conectando, Emitiendo, Error };

// Lo que la ventana muestra de cada encoder de la lista.
struct InfoEncoder {
  std::string id, nombre, servidor;
  EstadoEncoder estado = EstadoEncoder::Desconectado;
  bool autoConectar = false;
  bool manualDesconectado = false;
  long bytes = 0;
  std::string detalle;      // el motivo cuando algo falla
  std::string estadoTexto() const;
};

class GestorEncoders {
 public:
  GestorEncoders();
  ~GestorEncoders();
  GestorEncoders(const GestorEncoders&) = delete;
  GestorEncoders& operator=(const GestorEncoders&) = delete;

  // Frecuencia del aire, la misma del motor.
  void frecuencia(int hz) { frecuencia_ = hz; }

  // Toma la lista de la configuración. Lo que ya estaba emitiendo sigue emitiendo.
  void configurar(const std::vector<EncoderCfg>& lista);
  // Arranca los que tienen autoconexión prendida. Devuelve cuántos quedaron emitiendo.
  int arrancar();
  // Conecta todos los de la lista, tengan o no la autoconexión prendida (el botón Conectar).
  int arrancarTodos();
  // Corta todo y no vuelve a conectar hasta que se lo pida a mano.
  void detenerTodo();
  // Conecta uno a mano. Devuelve false con el motivo si el servidor no aceptó.
  bool conectar(const std::string& id, std::string& error);
  void desconectar(const std::string& id);
  bool emitiendo() const;

  // El aire: cada encoder activo lo codifica a su bitrate y lo manda. No bloquea.
  void escribirAire(const float* muestras, int cuadros);
  void actualizarMetadata(const std::string& titulo);

  std::vector<InfoEncoder> estado() const;
  // Cada cuánto se revisa si hay que reconectar (el valor de él).
  static const int kReintentoMs = 10000;

 private:
  struct Envio;
  struct Activo;
  std::shared_ptr<Envio> abrirEnvio(const EncoderCfg& cfg, std::string& error);
  void cerrarEnvio(const std::shared_ptr<Envio>& envio);
  int arrancarLista(bool todos);
  void vigilar();                       // el bucle de reconexión
  Activo* buscar(const std::string& id);

  mutable std::mutex candado_;
  std::vector<std::unique_ptr<Activo>> activos_;
  std::thread hilo_;
  std::atomic<bool> corriendo_{false};
  int frecuencia_ = 44100;
};

}  // namespace olp

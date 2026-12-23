#pragma once
// Encoder a Icecast 2 y Shoutcast 1, en C++ portable: arma el pedido, lee la respuesta y lleva el
// estado de la conexión. El envío por red lo hace quien lo use, así este módulo se prueba sin
// placa, sin red y en cualquier sistema.
#include <string>
#include <vector>

namespace olp {

enum class ProtocoloEmision { Icecast2, Shoutcast1 };

// Datos que se configuran una vez por codificador.
struct EmisionCfg {
  ProtocoloEmision protocolo = ProtocoloEmision::Icecast2;
  std::string servidor;        // host o IP, sin puerto
  int puerto = 8000;
  std::string puntoDeMontaje = "/stream";  // en Shoutcast va en la línea del pedido, no en el cuerpo
  std::string usuario = "source";
  std::string clave;
  std::string nombre;
  std::string genero;
  std::string descripcion;
  std::string tipoDeAudio = "audio/mpeg";
  int bitrateKbps = 128;
  bool publico = false;
  std::string userAgent = "Ol Producciones Broadcaster";
};

// El pedido de emisión completo, listo para mandar por el socket.
std::string pedidoDeEmision(const EmisionCfg& cfg);

// Cabecera de metadatos de Icecast para el título que suena. Devuelve vacío si no hay título.
std::string bloqueDeMetadata(const std::string& titulo);

// Cómo contestó el servidor. Se le pasa lo que llegó hasta el fin de las cabeceras.
enum class RespuestaEmision { Aceptada, ClaveRechazada, NoEncontrado, MontajeOcupado, Error, Incompleta };
RespuestaEmision leerRespuesta(const std::string& cabeceras);
std::string textoDeRespuesta(RespuestaEmision r);

// Estado de una emisión. La conexión y el envío de audio los maneja quien usa el módulo; acá solo
// se decide qué significa cada paso.
enum class EstadoEmision { Cerrada, Conectando, Emitiendo, Cortada, Fallada };
struct Emision {
  EmisionCfg cfg;
  EstadoEmision estado = EstadoEmision::Cerrada;
  int intentos = 0;
  std::string motivo;

  void conectar();
  void aceptada();
  void rechazada(RespuestaEmision r);
  void seCorto(const std::string& porQue);
  // Cuánto esperar antes de reintentar, en segundos: 1, 2, 4, 8 y después cada 15.
  int esperaAntesDeReintentar() const;
  bool debeReintentar() const;
};

// Conexión real con el servidor: abre el socket, manda el pedido, lee la respuesta y después
// entrega el audio ya codificado. Si algo se corta, cierra y lo informa; el que la usa decide
// cuándo reintentar (ver Emision::esperaAntesDeReintentar).
class ConexionEmision {
 public:
  ConexionEmision() = default;
  ~ConexionEmision();
  ConexionEmision(const ConexionEmision&) = delete;
  ConexionEmision& operator=(const ConexionEmision&) = delete;

  // Abre la conexión y manda el pedido. Devuelve false con el motivo si no se pudo emitir.
  bool abrir(const EmisionCfg& cfg, std::string& error);
  bool enviar(const unsigned char* datos, int cuantos);
  void cerrar();
  bool abierta() const { return socket_ >= 0; }
  long bytesEnviados() const { return enviados_; }

 private:
  long socket_ = -1;
  long enviados_ = 0;
};

}  // namespace olp

#pragma once
// Puente para salir de CGNAT sin abrir puertos ni pedir IP pública.
//
// La estación abre una conexión de salida hacia el servidor del puente y la mantiene viva con
// latidos. Cada oyente que llega al servidor se convierte en un canal dentro de esa conexión, y
// en la estación cada canal abre una conexión local al servidor de audio que corre en la misma
// máquina. El servidor del puente no entiende el audio: solo lo pasa.
//
// Este archivo tiene el protocolo (marcos y saludos) y el lado de la estación. El servidor del
// puente es un programa aparte, en servidor-puente/.
#include <atomic>
#include <cstddef>
#include <functional>
#include <mutex>
#include <string>
#include <thread>

namespace olp {
namespace puente {

// Saludo en texto, una línea, antes de los marcos.
//   estación: "OLPBRIDGE 1 <estación> <clave> <destino>"
//   oyente:   "OLPESCUCHA 1 <estación> <clave>"
// El servidor contesta "OK" o "NO <motivo>".
constexpr const char* SALUDO_ESTACION = "OLPBRIDGE 1";
constexpr const char* SALUDO_ESCUCHA = "OLPESCUCHA 1";

// Tipos de marco. Cabecera de 9 bytes: tipo (1) + canal (4, big endian) + largo (4, big endian).
enum class Tipo : unsigned char {
  Abrir = 1,     // servidor -> estación: llegó un oyente, abrí el canal
  Abierto = 2,   // estación -> servidor: el canal quedó abierto
  Falla = 3,     // estación -> servidor: no se pudo abrir, el motivo va en los datos
  Datos = 4,     // los dos lados: bytes del canal
  Cerrar = 5,    // los dos lados: se cierra el canal
  Latido = 6,    // estación -> servidor
  LatidoOk = 7,  // servidor -> estación
};

constexpr size_t CABECERA = 9;
constexpr size_t MAX_DATOS = 32768;

// Arma un marco completo, listo para el socket.
std::string armarMarco(Tipo tipo, unsigned int canal, const void* datos, size_t cuantos);
std::string armarMarco(Tipo tipo, unsigned int canal, const std::string& datos);

enum class Marco { Falta, Listo, Roto };

// Saca un marco del principio del acumulado. Si está entero, lo entrega y avanza "usado".
Marco leerMarco(const std::string& acumulado, size_t& usado, Tipo& tipo, unsigned int& canal,
                std::string& datos);

// Separa "host:puerto". Devuelve falso si falta el puerto o el número no sirve.
bool partirDestino(const std::string& destino, std::string& host, int& puerto);

// Texto corto de un tipo de marco, para el registro.
std::string nombreDeTipo(Tipo tipo);

}  // namespace puente

// Lo que se configura en la pestaña Puente.
struct PuenteCfg {
  bool usar = false;          // si está apagado, no se conecta a nada
  std::string servidor;       // host o IP del servidor del puente
  int puerto = 0;
  std::string estacion;       // nombre corto de la estación en el servidor
  std::string clave;          // clave de la estación
  std::string destino;        // a dónde abrir los canales: "127.0.0.1:9000"
};

// El lado de la estación. Corre en su propio hilo, reconecta solo y avisa por el registro.
class Puente {
 public:
  using Aviso = std::function<void(const std::string&)>;

  Puente() = default;
  ~Puente();
  Puente(const Puente&) = delete;
  Puente& operator=(const Puente&) = delete;

  // Arranca con esta configuración. Si ya estaba andando, primero se detiene.
  void iniciar(const PuenteCfg& cfg, Aviso aviso);
  void detener();

  bool andando() const { return andando_; }
  bool conectado() const { return conectado_; }
  // "apagado", "conectando", "conectado", "reconectando" o el motivo de la última caída.
  std::string estado() const;
  int canalesAbiertos() const { return canales_; }

 private:
  void hilo();
  bool conectar(class PuentePrivado& p);
  void bucle(class PuentePrivado& p);
  void avisar(const std::string& texto);
  void caer(const std::string& motivo);

  PuenteCfg cfg_;
  Aviso aviso_;
  mutable std::mutex candado_;
  std::string estado_ = "apagado";
  std::atomic<bool> andando_{false};
  std::atomic<bool> conectado_{false};
  std::atomic<int> canales_{0};
  std::thread trabajador_;
};

}  // namespace olp

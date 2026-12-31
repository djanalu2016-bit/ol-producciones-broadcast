#pragma once
// Servidor directo de audio remoto.
//
// Es el que permite que un receptor se conecte a la radio sin pasar por un servidor de streaming:
// el receptor abre una conexión, se identifica con usuario y clave, elige el bitrate y desde ahí
// recibe el audio que la estación publica para ese bitrate.
//
// Protocolo (el mismo de la app de Rubén, para que sus receptores y los nuestros se entiendan):
//   - cada paquete lleva 2 bytes de largo adelante, big endian, máximo 4000 bytes;
//   - el receptor manda un JSON con "user", "password", "bitrate" y, si quiere el reloj de la
//     cadena, "srb_clock_v1": true;
//   - el servidor contesta "OK" o "ERR";
//   - después van los paquetes de audio y, cada 5 segundos, un paquete de reloj de 24 bytes que
//     el receptor no decodifica: lo usa para alinearse.
//
// El TLS lo hace SChannel, que viene con Windows. Si no se le dan certificado y clave, el
// servidor habla sin TLS, que sirve para probar y para correr detrás de nuestro puente.
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace olp {

// Largo máximo de un paquete del protocolo.
constexpr int MAX_PAQUETE_DIRECTO = 4000;

struct ServidorDirectoCfg {
  bool usar = false;
  int puerto = 9000;
  std::string certRuta;   // certificado en PEM. Vacío: sin TLS.
  std::string claveRuta;  // clave privada en PEM (PKCS#8). Vacío: sin TLS.
};

struct ClienteDirecto {
  std::string nombre;
  int kbps = 0;
  bool reloj = false;
};

// El paquete de reloj de la cadena: 24 bytes. El receptor lo aparta del audio y lo usa para
// alinearse con la estación.
std::vector<unsigned char> paqueteDeReloj();
// Reconoce un paquete de reloj. Si lo es, devuelve verdadero y deja la hora UTC en microsegundos.
bool esPaqueteDeReloj(const void* datos, size_t cuantos, long long* utcMicrosegundos = nullptr);

class ServidorDirecto {
 public:
  // Decide si este usuario, con esta clave, puede escuchar a ese bitrate.
  using Autorizar = std::function<bool(const std::string& usuario, const std::string& clave, int kbps)>;
  using Aviso = std::function<void(const std::string&)>;

  ServidorDirecto();
  ~ServidorDirecto();
  ServidorDirecto(const ServidorDirecto&) = delete;
  ServidorDirecto& operator=(const ServidorDirecto&) = delete;

  // Abre el puerto y queda esperando receptores. Devuelve falso y deja el motivo en "error".
  bool iniciar(const ServidorDirectoCfg& cfg, Autorizar autorizar, Aviso aviso, std::string& error);
  void detener();

  bool andando() const;
  int puerto() const;

  // Manda un paquete a todos los receptores anotados en ese bitrate. Devuelve cuántos lo recibieron.
  int publicar(int kbps, const void* datos, size_t cuantos);

  std::vector<ClienteDirecto> clientes() const;
  // Corta la conexión de un receptor por su nombre de usuario.
  bool desconectar(const std::string& nombre);

 private:
  class Privado;
  std::unique_ptr<Privado> p_;
};

}  // namespace olp

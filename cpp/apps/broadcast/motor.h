// Motor de aire del Broadcaster en C++ (fase 1).
// Junta lo que ya tiene la biblioteca: lista de reproducción, decodificador, cadena de aire
// (-14 LUFS y limitador), salida de audio, micrófono y codificador MP3 hacia Icecast o Shoutcast.
// La ventana solo lo maneja; acá no hay interfaz ni avisos hablados.
#pragma once

#include <atomic>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include <olp/efectos_canal.h>
#include <olp/servidor_integrado.h>
#include <olp/config.h>
#include <olp/gestor_encoders.h>
#include <olp/retransmision.h>

namespace olpb {

struct Estado {
  std::string pista;             // qué está sonando (la principal si suena, si no la auxiliar)
  std::string pistaPrincipal, pistaAuxiliar;
  bool sonandoPrincipal = false, sonandoAuxiliar = false;
  bool pisando = false;              // un pisador sonando encima
  std::string pistaPisador;
  double picoDb = -120.0;            // pico de salida desde el último reinicio, en dBFS
  int saturados = 0;                 // muestras que llegaron a 1.0 o más
  bool reproduciendo = false;
  bool microfono = false;
  bool emitiendo = false;
  bool integrada = false;        // el que está al aire es el servidor integrado
  std::string detalleEmision;    // "emitiendo", "cortada", "sin conectar"
  bool grabando = false;
  std::string detalleGrabacion;
  // Aviso de la salida de sonido cuando dejó de responder. La ventana lo dice en voz alta una vez.
  std::string avisoSalida;
  int avisosSalida = 0;
  int marca = 0;                 // sube cada vez que cambia algo para mostrar
};

class Motor {
 public:
  struct Datos;  // estado interno; es público solo para que la captura del micrófono lo reciba
  Motor();
  ~Motor();

  bool iniciar(const std::string& dispositivoSalida, std::string& error);
  void terminar();
  bool activo() const { return corriendo_; }

  // banda 0 es Principal, banda 1 es Auxiliar (las dos pestañas de la ventana).
  void ponerLista(int banda, const std::vector<std::string>& pistas);
  std::vector<std::string> lista(int banda) const;

  void reproducir(int banda, int indice);   // indice -1 = seguir donde estaba
  void detenerPista(int banda);
  void siguiente(int banda);

  void volumenReproductor(int pct);
  void volumenGeneral(int pct);
  void microfono(bool abierto);
  void gananciaMicrofono(int pct);
  // Efectos del canal de micrófono (puerta de ruido, chorus, flanger, delay y reverb).
  void efectosMicrofono(const olp::AjustesEfectos& a);
  void atenuadorPorVoz(bool activo);
  // Locuciones horarias: a la hora en punto (y y media si se pide) suena el archivo que haya en la
  // carpeta con el nombre del minuto (h09m00.mp3, h09m30.wav, ...). Se pone encima sin cortar nada.
  void locucionesHorarias(bool activo, bool yMedia, const std::string& carpeta, int volumen);
  // Parrilla: los eventos que suenan solos a su hora, encima de lo que esté al aire. Se revisa una
  // vez por segundo; si hay varios a la misma hora, van primero los de prioridad alta.
  void parrilla(const std::vector<olp::EventoParrillaCfg>& eventos, int volumen);

  // Retransmisiones: otra emisora que entra al aire por internet, como una fuente más.
  // Se conecta y se corta desde Configuración, en la pestaña Retransmisiones.
  bool conectarRetransmision(const std::string& url, std::string& error);
  void desconectarRetransmision();
  std::string estadoRetransmision();   // "conectada", "reconectando", "cortada"
  std::string tituloRetransmision();   // lo que anuncia la emisora

  // Pisadores: suenan encima de la música sin cortarla. 'volumen' es el porcentaje del pisador
  // (el volumen general de pisadores ya viene multiplicado desde la ventana).
  void reiniciarPicos();
  bool pisar(const std::string& ruta, int volumen, std::string& error);
  void detenerPisador();

  // Cambia la salida de sonido sin cerrar el programa (se aplica al instante).
  bool cambiarSalida(const std::string& dispositivo, std::string& error);
  // Cambia el micrófono por número de dispositivo (-1 es el que elige Windows).
  void cambiarMicrofono(int indice, std::string& error);

  // La lista de encoders de la configuración: todos emiten a la vez y el que se cae se reconecta
  // solo cada 10 segundos. 'todos' conecta también los que no tienen la autoconexión prendida.
  bool emitirLista(const std::vector<olp::EncoderCfg>& lista, bool todos, std::string& error);
  // Lo que la ventana muestra de la lista: nombre, servidor y estado de cada uno.
  std::vector<olp::InfoEncoder> estadoEncoders();
  bool conectarEncoder(const std::string& id, std::string& error);
  void desconectarEncoder(const std::string& id);
  void cortarEmision();
  // Emisión con el servidor integrado: la radio sirve el audio desde esta misma máquina, sin
  // servidor de afuera. Los oyentes entran por HTTP al puerto y punto de montaje indicados.
  bool emitirIntegrado(const std::string& montaje, const std::string& nombre,
                       const std::string& genero, int kbps, int puerto, int maxOyentes,
                       bool exigirClave, const std::string& usuarios, std::string& error);
  // Cuántos oyentes hay escuchando la emisión integrada (-1 si no está andando).
  int oyentesIntegrado();

  // Copia del aire tal como sale, para publicarlo por el servidor directo a los receptores.
  // Se enciende sólo si hay servidor directo andando; si nadie la saca, no crece sin límite.
  void copiarAire(bool activo);
  int sacarAire(float* destino, int fotogramas);

  bool grabar(const std::string& ruta, int kbps, std::string& error);
  void detenerGrabacion();

  Estado estado();

 private:
  void bucle();
  bool cargarSiguiente(int banda);
  bool abrirMicrofono(std::string& error);
  void cerrarMicrofono();
  void mezclarMicrofono(float* destino, int fotogramas, olp::EfectosCanal* fx);

  Datos* d_ = nullptr;
  std::thread hilo_;
  std::atomic<bool> corriendo_{false};
};

}  // namespace olpb

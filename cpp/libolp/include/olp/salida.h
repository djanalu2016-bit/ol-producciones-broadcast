#pragma once
// Salida de audio a un dispositivo del sistema.
// Linux: ALSA (libasound), que también cubre PipeWire y PulseAudio por su plugin de ALSA.
// Se carga en tiempo de ejecución: si el equipo no tiene la biblioteca o no hay placa, abrir()
// devuelve false con el motivo y el aire sigue corriendo sin salida.
// Windows: pendiente (la versión de Windows sigue siendo la de C#).
#include <string>

namespace olp {

class Salida {
 public:
  Salida() = default;
  ~Salida();
  Salida(const Salida&) = delete;
  Salida& operator=(const Salida&) = delete;

  // Abre el dispositivo (por ejemplo "default" o "plughw:0,0"). Canales 2, S16 entrelazado.
  bool abrir(const std::string& dispositivo, int canales, int frecuencia, std::string& error);
  void cerrar();

  bool activa() const { return pcm_ != nullptr; }
  const std::string& dispositivo() const { return dispositivo_; }

  // Escribe 'cuadros' fotogramas estéreo entrelazados en float (-1..1).
  // Devuelve true si se enviaron todos; si hubo un error recuperable lo reintenta una vez.
  bool escribir(const float* muestras, int cuadros);

  // Fotogramas entregados al dispositivo desde que se abrió.
  long cuadrosEscritos() const { return escritos_; }
  // Por qué falló la última escritura (vacío si salió bien).
  const std::string& motivoDeFalla() const { return motivo_; }

 private:
  void* pcm_ = nullptr;      // snd_pcm_t* en Linux; en Windows no se usa
  void* funciones_ = nullptr;  // tabla de funciones cargadas de libasound
  void* win_ = nullptr;      // estado de la salida de Windows (waveOut)
  std::string dispositivo_;
  int canales_ = 2;
  int frecuencia_ = 44100;
  long escritos_ = 0;
  std::string motivo_;
};

}  // namespace olp

#pragma once
// Efectos de un canal de micrófono o línea: puerta de ruido, chorus, flanger, delay estéreo y
// reverb. La cadena es la misma que usa el motor de Servicios de Radio; acá sólo se envuelve.
#include <cstddef>
#include <vector>

namespace olp {

struct AjustesEfectos {
  // Puerta de ruido: cierra cuando no hay voz y deja pasar cuando la hay.
  bool puertaActiva = false;
  double puertaUmbralDb = -45.0;
  double puertaAtaqueMs = 5.0;
  double puertaSostenerMs = 150.0;
  double puertaSoltarMs = 250.0;
  double puertaReduccionDb = -60.0;

  bool chorusActivo = false;
  double chorusVelocidad = 0.8, chorusProfundidad = 0.25, chorusRetardoMs = 12.0,
         chorusAncho = 0.6, chorusMezcla = 0.35;

  bool flangerActivo = false;
  double flangerVelocidad = 0.25, flangerProfundidad = 0.7, flangerRetardoMs = 3.0,
         flangerAncho = 0.5, flangerMezcla = 0.4;

  bool delayActivo = false;
  double delayIzquierdaMs = 250.0, delayDerechaMs = 320.0, delayRealimentacion = 0.3,
         delayMezcla = 0.25;

  bool reverbActiva = false;
  double reverbPreRetardoMs = 20.0, reverbDecaimiento = 0.5, reverbAmortiguacion = 0.4,
         reverbAncho = 0.8, reverbMezcla = 0.2;
};

class EfectosCanal {
 public:
  EfectosCanal();
  ~EfectosCanal();
  EfectosCanal(const EfectosCanal&) = delete;
  EfectosCanal& operator=(const EfectosCanal&) = delete;

  bool abrir(int tasa);
  void ajustes(const AjustesEfectos& a);
  // Procesa un bloque estéreo entrelazado en el mismo lugar.
  void procesar(float* muestras, size_t marcos);
  void reiniciar();

 private:
  void* cadena_ = nullptr;
};

}  // namespace olp

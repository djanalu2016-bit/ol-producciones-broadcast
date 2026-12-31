#pragma once
// Reproductor de archivos con el motor de Servicios de Radio: su reproductor (deck_player) tal cual,
// con su reloj, sus fundidos y su encadenado de la pista siguiente. Debajo, la salida de sonido es la
// nuestra (waveOut), por el adaptador de audio_waveout.cpp.
// El audio ya decodificado entra por cargar(); el motor sigue decodificando con el decodificador de
// siempre, que es lo que su reproductor espera recibir.
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>

namespace olp {

class ReproductorRuben {
 public:
  ReproductorRuben();
  ~ReproductorRuben();
  ReproductorRuben(const ReproductorRuben&) = delete;
  ReproductorRuben& operator=(const ReproductorRuben&) = delete;

  // Carga una pista entera: PCM estéreo entrelazado en float (-1..1), 'marcos' pares.
  bool cargar(const float* pcm, std::int64_t marcos);
  // Fundido de entrada y de salida en segundos; curva 0..4, como su reproductor.
  void fundidos(double entradaSeg, double salidaSeg, int curva);
  // Arranca a sonar por la salida nuestra. 'dispositivo' -1 es el que elige Windows.
  bool reproducir(int dispositivo, double volumen, std::string& error);
  // Arma la pista siguiente para que entre mezclada en el solape final.
  bool encadenar(const float* pcm, std::int64_t marcos, double solapeSeg,
                 double entradaSeg, double salidaSeg, int curva);
  bool haySiguienteArmada() const;
  // Cuántas pistas encadenó desde que arrancó (para saber cuándo cambió de tema).
  std::int64_t generacion() const;
  void detener();

  std::int64_t posicion() const;
  std::int64_t marcos() const;
  bool sonando() const;

  // Copia a 'destino' lo que suena en este instante. Con 'sumar' lo mezcla sobre lo que ya había.
  std::int64_t leer(float* destino, std::int64_t marcos, bool sumar);

 private:
  void* deck_ = nullptr;
};

}  // namespace olp

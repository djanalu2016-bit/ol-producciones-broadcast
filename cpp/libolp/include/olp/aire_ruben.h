#pragma once
// La cadena de aire de Servicios de Radio (la de Rubén): su ciclo, su bus y su ruteo. Las fuentes
// entran por bloques, el ciclo mezcla y rutea, y sale un bloque por destino. Es su motor, no una
// imitación: son sus funciones, compiladas adentro del programa con su permiso escrito.
#include <cstddef>
#include <string>

namespace olp {

class CadenaRuben {
 public:
  CadenaRuben() = default;
  ~CadenaRuben();
  CadenaRuben(const CadenaRuben&) = delete;
  CadenaRuben& operator=(const CadenaRuben&) = delete;

  // Prepara el ciclo con el tamaño de bloque y la tasa del motor, y una salida.
  bool abrir(int tasa, std::size_t bloque, std::string& error);
  void cerrar();
  bool activa() const { return ciclo_ != nullptr; }

  // Registra una fuente con sus banderas de papel (relé, preescucha, atenuable, etc.).
  int fuente(const char* id, unsigned banderas);
  // Empuja un bloque a una fuente ya registrada.
  bool empujar(int fuente, const float* bloque);

  // Corre un ciclo y deja la mezcla del destino principal en salida.
  // microAbierto y atenuador vienen del estado del motor; el resto son ganancias de fundido.
  void correr(bool microAbierto, bool atenuador, float pisador, float* salida);

  // Banderas de papel, con el mismo significado que en su motor (engine.cpp, enum SrcFlag):
  // la de programa recibe el fundido del pisador y la de atenuación baja cuando habla el micrófono.
  // Ojo: no son las mismas que usa su bus; el bus numera distinto.
  static const unsigned kPrograma = 1;   // kSrcLocalProgramme
  static const unsigned kAtenuable = 2;  // kSrcDuck
  static const unsigned kSinBanderas = 0;

 private:
  void* ciclo_ = nullptr;
  std::size_t bloque_ = 0;
  int destino_ = -1;
};

}  // namespace olp

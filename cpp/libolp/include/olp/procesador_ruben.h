#pragma once
// El procesador de Servicios de Radio (el de Rubén), tal como lo usa su app: cuatro bandas con
// compresor enlazado, recorte suave y sin limitador final. Los valores son los de fábrica de su
// código, no una interpretación nuestra.
#include <cstddef>
#include <string>

namespace olp {

class ProcesadorRuben {
 public:
  ProcesadorRuben() = default;
  ~ProcesadorRuben();
  ProcesadorRuben(const ProcesadorRuben&) = delete;
  ProcesadorRuben& operator=(const ProcesadorRuben&) = delete;

  // Abre el procesador a la tasa del motor. Si ya estaba abierto a esa tasa, no hace nada.
  bool abrir(int tasa, std::string& error);
  void cerrar();
  bool activo() const { return handle_ != nullptr; }

  // Procesa un bloque entrelazado en el lugar.
  void procesar(float* muestras, std::size_t marcos);

  // Techo de protección guardado (su app lo deja en -0,5 dB y el limitador apagado).
  double techoDb() const { return techoDb_; }
  bool limitadorEncendido() const { return limitador_; }

 private:
  void* handle_ = nullptr;
  int tasa_ = 0;
  double techoDb_ = -0.5;
  bool limitador_ = false;
};

}  // namespace olp

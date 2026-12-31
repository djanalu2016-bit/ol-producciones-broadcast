#pragma once
// Procesador multibanda del aire: cuatro bandas, compresión enlazada por banda, carácter y
// ecualizador paramétrico. Va antes del ajuste de sonoridad y antes del limitador de la cadena:
// la etapa de limitación del programa sigue siendo una sola.
#include <cstddef>
#include <vector>

namespace olp {

struct AjustesMultibanda {
  bool activo = false;
  double umbralDb[4] = {-18.0, -18.0, -20.0, -22.0};
  double ratio[4] = {2.5, 2.5, 2.0, 2.0};
  double ataqueMs[4] = {15.0, 10.0, 8.0, 5.0};
  double recuperacionMs[4] = {180.0, 150.0, 120.0, 100.0};
  double refuerzoDb[4] = {0.0, 0.0, 0.0, 0.0};
  double caracter = 0.0;            // clip suave: 0 es nada, más es más caliente
  double gananciaSalidaDb = 0.0;
  bool limitadorPropio = false;     // por defecto apagado: limita la cadena, una sola vez
  double techoDb = -1.5;
  // Ecualizador paramétrico, después de la compresión. Vacío = sin ecualizador.
  std::vector<double> eqFrecuencias, eqGanancias;
};

class Multibanda {
 public:
  Multibanda();
  ~Multibanda();
  Multibanda(const Multibanda&) = delete;
  Multibanda& operator=(const Multibanda&) = delete;

  bool abrir(int tasa);
  void ajustes(const AjustesMultibanda& a);
  bool activo() const { return activo_ && motor_ != nullptr; }
  // Bloques estéreo entrelazados en float (-1..1), en el mismo lugar.
  void procesar(float* muestras, size_t marcos, int canales);
  void reiniciar();

 private:
  void* motor_ = nullptr;
  int tasa_ = 0;
  bool activo_ = false;
};

}  // namespace olp

#pragma once
// Medidor de sonoridad y pico real, según la norma de la UIT que usan las radios y los servicios de
// música (ITU-R BS.1770, la misma que la recomendación EBU R 128).
//
// Trabaja sobre bloques de muestras y no toca la placa: sirve igual para el motor, para el panel y
// para medir un archivo.
//
// Lo que mide:
// - Sonoridad integrada en LUFS, con las dos compuertas de la norma (absoluta y relativa).
// - Sonoridad momentánea (400 ms) y corta (3 s), para los medidores de pantalla.
// - Pico real en dBTP, con sobremuestreo, que es lo único que permite garantizar un techo entre
//   muestras. El pico de muestra solo no alcanza.
//
// Requiere 48 kHz, que es la frecuencia canónica del motor. Con otra frecuencia hay que convertir
// antes: los coeficientes del filtro de la norma están definidos para 48 kHz.
#include <cstddef>
#include <vector>

namespace olp {

// Coeficientes del filtro K calculados para una frecuencia de muestreo, para poder comprobarlos
// contra los que publica la norma. agudosB/gravesB llevan tres valores y agudosA/gravesA dos.
void coeficientesDelFiltroK(int tasa, double agudosB[3], double agudosA[2], double gravesB[3],
                            double gravesA[2]);

struct LecturaSonoridad {
  float integradaLufs = -120.0f;
  float momentaneaLufs = -120.0f;
  float cortaLufs = -120.0f;
  float picoRealDbtp = -120.0f;
  int bloques = 0;
};

class MedidorSonoridad {
 public:
  static const int TASA = 48000;  // la canónica del motor; la del medidor puede ser otra

  explicit MedidorSonoridad(int tasa = 48000);
  void reiniciar();
  int tasa() const { return tasa_; }
  // Muestras entrelazadas, uno o dos canales.
  void agregar(const float* entrelazadas, size_t marcos, int canales);
  float integradaLufs() const;
  float picoRealDbtp() const { return picoReal_ > 0.0f ? (float)(20.0 * log10_(picoReal_)) : -120.0f; }
  LecturaSonoridad leer() const;
  int bloques() const { return (int)bloques_.size(); }

 private:
  struct Biquad {
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
    double x1 = 0, x2 = 0, y1 = 0, y2 = 0;
    double paso(double x) {
      const double y = b0 * x + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2;
      x2 = x1; x1 = x; y2 = y1; y1 = y;
      return y;
    }
  };
  static double log10_(double v);

  void medirPicoReal(const float* entrelazadas, size_t marcos, int canales);

  Biquad etapa1_[2];
  Biquad etapa2_[2];
  std::vector<double> ventana_;   // últimos 400 ms de cuadrados sumados
  size_t ventanaUsada_ = 0, ventanaPos_ = 0;
  double sumaVentana_ = 0.0;
  long totalMuestras_ = 0, desdeBloque_ = 0;
  std::vector<double> bloques_;
  float picoReal_ = 0.0f;
  int tasa_ = 48000;
  int bloque_ = 19200, paso_ = 4800;
  double k1_[2][3] = {{0}};  // coeficientes del filtro K, calculados para la tasa del medidor
  double k2_[2][3] = {{0}};
};

}  // namespace olp

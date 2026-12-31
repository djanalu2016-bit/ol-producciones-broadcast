#pragma once
// Cadena de aire: la que decide cómo sale el programa. Toma las fuentes con sus ganancias, las
// suma, aplica la atenuación por voz, el ajuste de sonoridad del programa y un único limitador con
// techo de pico real.
//
// Cumple lo que pidió Ana para todas las apps: -14 LUFS integrados, pico real por debajo de -1,5
// dBTP, una sola etapa de limitación y nada que empareje cada entrada por su cuenta. El ajuste de
// sonoridad es del programa entero, lento y con rango acotado: no es un AGC por fuente.
//
// Es lógica pura sobre muestras: no abre placa ni archivos, así se prueba en cualquier máquina.
#include <cstddef>
#include <deque>
#include <utility>
#include <vector>

#include "olp/multibanda.h"
#include "olp/sonoridad.h"

namespace olp {

struct FuenteDeAire {
  const float* muestras = nullptr;  // entrelazadas, igual que la salida
  float gananciaDb = 0.0f;
  bool esMusica = true;   // la voz no se atenúa cuando habla el micrófono
  bool silenciada = false;
};

struct AjustesDeAire {
  float objetivoLufs = -14.0f;      // sonoridad del programa
  float techoDbtp = -1.5f;          // techo de pico real
  bool ajusteDeSonoridad = true;    // el que lleva el programa al objetivo
  // Cuánto puede corregir el ajuste. Para bajar, amplio: todo tiene que poder llegar a -14 LUFS,
  // aunque el archivo venga muy caliente. Para subir, acotado: subir de más saca a la luz el ruido
  // de fondo de una grabación floja.
  float rangoBajadaDb = 30.0f;
  float rangoSubidaDb = 12.0f;
  float velocidadAjusteDbPorSeg = 0.5f;  // lento a propósito
  float atenuacionMusicaDb = -12.0f;     // cuánto baja la música cuando se habla
  float anticipacionMs = 5.0f;           // ventana del limitador
  // Con esto la cadena sólo suma y mide: la compresión, la sonoridad y la limitación las hace el
  // procesador de Servicios de Radio (el de Rubén). Se usa cuando manda su cadena.
  bool soloSuma = false;
};

struct EstadoDeAire {
  float gananciaAjusteDb = 0.0f;
  float reduccionLimitadorDb = 0.0f;   // cuánto está limitando ahora
  LecturaSonoridad sonoridad;
};

class CadenaDeAire {
 public:
  explicit CadenaDeAire(int tasa = 48000);

  void ajustes(const AjustesDeAire& a) { ajustes_ = a; }

  // Procesador multibanda. Se aplica sobre la mezcla, antes del ajuste de sonoridad y antes del
  // limitador: así el ajuste mide lo que va a salir y la limitación sigue siendo una sola.
  void procesador(const AjustesMultibanda& a);
  bool procesadorActivo() const { return procesador_.activo(); }
  const AjustesDeAire& ajustes() const { return ajustes_; }

  // Procesa un bloque. salida y las fuentes tienen la misma cantidad de marcos y canales.
  void procesar(const std::vector<FuenteDeAire>& fuentes, float* salida, size_t marcos, int canales);

  // Cuánto hay que atenuar la música ahora (0 = nada, 1 = todo lo configurado). Lo maneja quien
  // detecta la voz; acá solo se aplica.
  // Fija la ganancia de una vez, para un programa que ya se midió entero (un archivo de la lista).
  // Así la primera muestra ya sale a la sonoridad pedida y no hay que esperar a que el ajuste
  // llegue de a poco. Devuelve la ganancia que quedó, en dB.
  float fijarGananciaDePrograma(float lufsDelPrograma);

  // La ganancia que corresponde a un programa que mide esto, sin aplicarla.
  float gananciaPara(float lufsDelPrograma) const;

  void atenuacionDeMusica(float cuanto) { atenuacion_ = cuanto < 0 ? 0 : (cuanto > 1 ? 1 : cuanto); }

  EstadoDeAire estado() const;
  void reiniciar();

 private:
  void limitar(float* muestras, size_t marcos, int canales);

  AjustesDeAire ajustes_;
  Multibanda procesador_;
  MedidorSonoridad medidor_;         // lo que sale
  MedidorSonoridad medidorEntrada_;  // la mezcla antes del ajuste: de acá sale la corrección
  int tasa_ = 48000;
  float atenuacion_ = 0.0f;
  double gananciaAjusteDb_ = 0.0;
  double reduccionDb_ = 0.0;
  std::vector<double> historiaGanancia_;  // ganancia pedida por muestra, para la anticipación
  size_t historiaPos_ = 0;
  std::vector<float> retardo_;            // la señal se retrasa la anticipación
  size_t retardoPos_ = 0;
  std::deque<std::pair<size_t, double>> minimos_;  // mínimo corredizo de la ventana
  std::vector<float> mezcla_;             // buffer propio: la salida puede ser tambien una fuente
  double env_ = 1.0;                      // ganancia del limitador que se está aplicando
};

}  // namespace olp

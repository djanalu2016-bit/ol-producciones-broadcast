#include <olp/procesador_ruben.h>
#include <olp/registro.h>

#include <vector>

namespace olp {
namespace {

// Interfaz del procesador de Servicios de Radio (multiband.cpp de su copia).
extern "C" {
void* srb_mb_create(int sample_rate);
void srb_mb_destroy(void* ptr);
void srb_mb_set_band(void* ptr, int banda, double umbral_db, double ratio, double ataque_ms,
                     double rec_ms, double refuerzo_db);
void srb_mb_set_drive(void* ptr, double drive);
void srb_mb_set_output_gain_db(void* ptr, double db);
void srb_mb_set_limiter_enabled(void* ptr, int activo);
void srb_mb_set_limiter_ceiling_db(void* ptr, double db);
void srb_mb_process(void* ptr, const float* entrada, float* salida, int frames);
}

// Valores de fábrica, tal como los aplica su app (processor_preview_engine.py, forma "Dance"):
// umbral en dBFS, relación, ataque en ms, liberación en ms.
struct Banda { double umbral, relacion, ataque, liberacion; };
const Banda kBands[4] = {
    {-14.0, 4.0, 15.0, 120.0},
    {-16.0, 2.5, 5.0, 80.0},
    {-18.0, 2.0, 1.0, 60.0},
    {-20.0, 2.0, 0.5, 50.0},
};
// Realce por banda cuando no hay ecualizador, y drive de su forma "Dance".
const double kRefuerzo[4] = {3.0, 2.0, 1.5, 2.0};
const double kDrive = 1.5;
const double kGananciaSalidaDb = 0.0;
const double kTechoDb = -0.5;

}  // namespace

ProcesadorRuben::~ProcesadorRuben() { cerrar(); }

bool ProcesadorRuben::abrir(int tasa, std::string& error) {
  if (handle_ && tasa_ == tasa) return true;
  cerrar();
  if (tasa < 14000 || tasa > 192000) {
    error = "la tasa de muestreo no sirve para el procesador";
    return false;
  }
  handle_ = srb_mb_create(tasa);
  if (!handle_) {
    error = "no se pudo abrir el procesador de Servicios de Radio";
    return false;
  }
  tasa_ = tasa;
  for (int i = 0; i < 4; i++)
    srb_mb_set_band(handle_, i, kBands[i].umbral, kBands[i].relacion, kBands[i].ataque,
                    kBands[i].liberacion, kRefuerzo[i]);
  srb_mb_set_drive(handle_, kDrive);
  srb_mb_set_output_gain_db(handle_, kGananciaSalidaDb);
  srb_mb_set_limiter_ceiling_db(handle_, kTechoDb);
  // Su app deja el limitador final apagado a propósito: la protección es el recorte suave.
  srb_mb_set_limiter_enabled(handle_, limitador_ ? 1 : 0);
  anotar("audio: procesador de Servicios de Radio abierto a " + std::to_string(tasa) +
         " Hz, cuatro bandas, limitador final apagado");
  return true;
}

void ProcesadorRuben::cerrar() {
  if (handle_) srb_mb_destroy(handle_);
  handle_ = nullptr;
  tasa_ = 0;
}

void ProcesadorRuben::procesar(float* muestras, std::size_t marcos) {
  if (!handle_ || !muestras || marcos == 0) return;
  // Su función procesa en el lugar: entrada y salida pueden ser el mismo búfer.
  srb_mb_process(handle_, muestras, muestras, (int)marcos);
}

}  // namespace olp

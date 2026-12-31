#include <olp/multibanda.h>

namespace olp {
namespace {
extern "C" {
void* srb_mb_create(int sample_rate);
void srb_mb_destroy(void* ptr);
void srb_mb_reset(void* ptr);
void srb_mb_set_band(void* ptr, int banda, double umbral_db, double ratio, double ataque_ms,
                     double rec_ms, double refuerzo_db);
void srb_mb_set_drive(void* ptr, double drive);
void srb_mb_set_output_gain_db(void* ptr, double db);
void srb_mb_set_limiter_enabled(void* ptr, int activo);
void srb_mb_set_limiter_ceiling_db(void* ptr, double db);
int srb_mb_set_equalizer(void* ptr, const double* frecuencias, const double* ganancias, int cuantas);
void srb_mb_process(void* ptr, const float* entrada, float* salida, int frames);
}
}  // namespace

Multibanda::Multibanda() = default;
Multibanda::~Multibanda() {
  if (motor_) srb_mb_destroy(motor_);
}

bool Multibanda::abrir(int tasa) {
  if (motor_) {
    srb_mb_destroy(motor_);
    motor_ = nullptr;
  }
  motor_ = srb_mb_create(tasa);
  tasa_ = tasa;
  activo_ = false;
  return motor_ != nullptr;
}

void Multibanda::ajustes(const AjustesMultibanda& a) {
  if (!motor_) return;
  for (int i = 0; i < 4; ++i)
    srb_mb_set_band(motor_, i, a.umbralDb[i], a.ratio[i], a.ataqueMs[i], a.recuperacionMs[i],
                    a.refuerzoDb[i]);
  srb_mb_set_drive(motor_, a.caracter);
  srb_mb_set_output_gain_db(motor_, a.gananciaSalidaDb);
  srb_mb_set_limiter_enabled(motor_, a.limitadorPropio ? 1 : 0);
  srb_mb_set_limiter_ceiling_db(motor_, a.techoDb);
  if (!a.eqFrecuencias.empty() && a.eqFrecuencias.size() == a.eqGanancias.size())
    srb_mb_set_equalizer(motor_, a.eqFrecuencias.data(), a.eqGanancias.data(),
                         (int)a.eqFrecuencias.size());
  activo_ = a.activo;
}

void Multibanda::procesar(float* muestras, size_t marcos, int canales) {
  if (!activo() || muestras == nullptr || marcos == 0 || canales != 2) return;
  srb_mb_process(motor_, muestras, muestras, (int)marcos);
}

void Multibanda::reiniciar() {
  if (motor_) srb_mb_reset(motor_);
}

}  // namespace olp

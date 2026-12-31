#include <olp/aire_ruben.h>
#include <olp/registro.h>

#include <cmath>
#include <cstdint>
#include <vector>

namespace olp {
namespace {
// Interfaz del ciclo de Servicios de Radio (cycle_driver.cpp de su copia).
extern "C" {
int srb_cyc_abi();
void* srb_cyc_create(std::size_t frames, double rate);
void srb_cyc_destroy(void* h);
int srb_cyc_add_source(void* h, const char* id, unsigned flags);
int srb_cyc_submit(void* h, int src, int layer, const float* block);
int srb_cyc_add_dest(void* h, const char* name, int kind, double volume, int mute_on_mic, int preview,
                     int variant, int minus2, int routes_null, int encoder_mode);
uint64_t srb_cyc_run(void* h, int tok_active, int event_active, const char* event_source, int mic_open,
                     double pisador, double previous_gain, double toks_gain, const float* duck_env,
                     double duck_scalar, uint64_t auto_mask, const int* has_env,
                     const double* env_elapsed, const double* env_duration, const int* env_entering,
                     const int* slot_order, int nslots, float* const* out_ptrs, int nout,
                     float* server_out);
}

// Cuánto baja la música cuando habla el micrófono, igual que en nuestra cadena anterior.
const double kAtenuacionDb = -12.0;
}  // namespace

CadenaRuben::~CadenaRuben() { cerrar(); }

bool CadenaRuben::abrir(int tasa, std::size_t bloque, std::string& error) {
  if (ciclo_ && bloque_ == bloque) return true;
  cerrar();
  if (bloque == 0 || tasa <= 0) {
    error = "el tamaño de bloque o la tasa no sirven para el ciclo";
    return false;
  }
  ciclo_ = srb_cyc_create(bloque, (double)tasa);
  if (!ciclo_) {
    error = "no se pudo abrir el ciclo de Servicios de Radio";
    return false;
  }
  bloque_ = bloque;
  destino_ = srb_cyc_add_dest(ciclo_, "salida", 0, 1.0, 0, 0, 0, 0, 1, 0);
  if (destino_ < 0) {
    cerrar();
    error = "el ciclo no tomó la salida";
    return false;
  }
  anotar("audio: cadena de Servicios de Radio abierta (ciclo y bus), bloque de " +
         std::to_string((int)bloque) + " marcos a " + std::to_string(tasa) + " Hz");
  return true;
}

void CadenaRuben::cerrar() {
  if (ciclo_) srb_cyc_destroy(ciclo_);
  ciclo_ = nullptr;
  destino_ = -1;
  bloque_ = 0;
}

int CadenaRuben::fuente(const char* id, unsigned banderas) {
  if (!ciclo_ || !id) return -1;
  return srb_cyc_add_source(ciclo_, id, banderas);
}

bool CadenaRuben::empujar(int fuente, const float* bloque) {
  if (!ciclo_ || fuente < 0 || !bloque) return false;
  return srb_cyc_submit(ciclo_, fuente, 0, bloque) == 1;
}

void CadenaRuben::correr(bool microAbierto, bool atenuador, float pisador, float* salida) {
  if (!ciclo_ || !salida) return;
  const double atenuacion = (microAbierto && atenuador)
                                ? std::pow(10.0, kAtenuacionDb / 20.0)
                                : 1.0;
  float* salidas[1] = {salida};
  srb_cyc_run(ciclo_, 0, 0, nullptr, microAbierto ? 1 : 0, (double)pisador, 1.0, 1.0, nullptr,
              atenuacion, 0, nullptr, nullptr, nullptr, nullptr, nullptr, 0, salidas, 1, nullptr);
}

}  // namespace olp

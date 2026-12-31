#include <olp/efectos_canal.h>

namespace olp {
namespace {
extern "C" {
void* srb_chan_create(int sample_rate);
void srb_chan_destroy(void* h);
void srb_chan_set_sample_rate(void* h, int sample_rate);
void srb_chan_set_gate(void* h, int enabled, double threshold_db, double attack_ms, double hold_ms,
                       double release_ms, double reduction_db);
void srb_chan_set_mod(void* h, int which, int enabled, double rate, double depth, double delay,
                      double width, double mix);
void srb_chan_set_delay(void* h, int enabled, double left_ms, double right_ms, double feedback,
                        double mix);
void srb_chan_set_reverb(void* h, int enabled, double predelay_ms, double decay, double damping,
                         double width, double mix);
void srb_chan_process(void* h, const float* in, std::size_t frames, float* wet, float* v_none,
                      float* v_delay, float* v_reverb);
}
float* reservar(size_t cuantos) { return new float[cuantos](); }
}  // namespace

EfectosCanal::EfectosCanal() = default;
EfectosCanal::~EfectosCanal() {
  if (cadena_) srb_chan_destroy(cadena_);
}

bool EfectosCanal::abrir(int tasa) {
  if (cadena_) {
    srb_chan_destroy(cadena_);
    cadena_ = nullptr;
  }
  cadena_ = srb_chan_create(tasa);
  return cadena_ != nullptr;
}

void EfectosCanal::ajustes(const AjustesEfectos& a) {
  if (!cadena_) return;
  srb_chan_set_gate(cadena_, a.puertaActiva ? 1 : 0, a.puertaUmbralDb, a.puertaAtaqueMs,
                    a.puertaSostenerMs, a.puertaSoltarMs, a.puertaReduccionDb);
  srb_chan_set_mod(cadena_, 0, a.chorusActivo ? 1 : 0, a.chorusVelocidad, a.chorusProfundidad,
                   a.chorusRetardoMs, a.chorusAncho, a.chorusMezcla);
  srb_chan_set_mod(cadena_, 1, a.flangerActivo ? 1 : 0, a.flangerVelocidad, a.flangerProfundidad,
                   a.flangerRetardoMs, a.flangerAncho, a.flangerMezcla);
  srb_chan_set_delay(cadena_, a.delayActivo ? 1 : 0, a.delayIzquierdaMs, a.delayDerechaMs,
                     a.delayRealimentacion, a.delayMezcla);
  srb_chan_set_reverb(cadena_, a.reverbActiva ? 1 : 0, a.reverbPreRetardoMs, a.reverbDecaimiento,
                      a.reverbAmortiguacion, a.reverbAncho, a.reverbMezcla);
}

void EfectosCanal::procesar(float* muestras, size_t marcos) {
  if (!cadena_ || !muestras || marcos == 0) return;
  // La cadena del motor entrega la salida y tres variantes; usamos la salida (wet) en el lugar.
  static thread_local std::vector<float> extra;
  const size_t cuantos = marcos * 2;
  if (extra.size() < cuantos) extra.resize(cuantos);
  srb_chan_process(cadena_, muestras, marcos, muestras, extra.data(), extra.data(), extra.data());
}

void EfectosCanal::reiniciar() {
  if (!cadena_) return;
  srb_chan_destroy(cadena_);
  cadena_ = nullptr;
}

}  // namespace olp

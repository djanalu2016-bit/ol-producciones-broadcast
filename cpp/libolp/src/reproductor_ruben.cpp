#include <olp/reproductor_ruben.h>

extern "C" {
void* srb_deck_create();
void srb_deck_destroy(void* h);
std::int64_t srb_deck_load(void* h, const float* pcm, std::int64_t frames);
std::int64_t srb_deck_frames(void* h);
std::int64_t srb_deck_position(void* h);
int srb_deck_state(void* h);
int srb_deck_playn(void* h, const int* devices, const double* volumes, int count,
                   char* err, std::size_t err_size);
void srb_deck_set_fade(void* h, double in_s, double out_s, int curve);
int srb_deck_queue_next(void* h, const float* pcm, std::int64_t frames, double overlap_s,
                        double fade_in_s, double fade_out_s, int curve);
int srb_deck_next_armed(void* h);
void srb_deck_stop(void* h);
std::int64_t srb_deck_mix_read(void* h, float* dst, std::int64_t frames, int add);
std::uint64_t srb_deck_generation(void* h);
}

namespace olp {

ReproductorRuben::ReproductorRuben() : deck_(srb_deck_create()) {}

ReproductorRuben::~ReproductorRuben() {
  if (!deck_) return;
  srb_deck_stop(deck_);
  srb_deck_destroy(deck_);
  deck_ = nullptr;
}

bool ReproductorRuben::cargar(const float* pcm, std::int64_t marcos) {
  if (!deck_ || !pcm || marcos <= 0) return false;
  return srb_deck_load(deck_, pcm, marcos) >= 0;
}

void ReproductorRuben::fundidos(double entradaSeg, double salidaSeg, int curva) {
  if (deck_) srb_deck_set_fade(deck_, entradaSeg, salidaSeg, curva);
}

bool ReproductorRuben::reproducir(int dispositivo, double volumen, std::string& error) {
  if (!deck_) { error = "el reproductor no está creado"; return false; }
  int dev = dispositivo;
  double vol = volumen < 0.0 ? 0.0 : volumen;
  char detalle[256] = {0};
  if (srb_deck_playn(deck_, &dev, &vol, 1, detalle, sizeof(detalle)) != 0) {
    error = detalle[0] ? detalle : "no se pudo abrir la salida de sonido";
    return false;
  }
  return true;
}

bool ReproductorRuben::encadenar(const float* pcm, std::int64_t marcos, double solapeSeg,
                                 double entradaSeg, double salidaSeg, int curva) {
  if (!deck_) return false;
  return srb_deck_queue_next(deck_, pcm, marcos, solapeSeg, entradaSeg, salidaSeg, curva) == 1;
}

bool ReproductorRuben::haySiguienteArmada() const {
  return deck_ && srb_deck_next_armed(deck_) != 0;
}

std::int64_t ReproductorRuben::generacion() const {
  return deck_ ? srb_deck_generation(deck_) : 0;
}

void ReproductorRuben::detener() {
  if (deck_) srb_deck_stop(deck_);
}

std::int64_t ReproductorRuben::posicion() const { return deck_ ? srb_deck_position(deck_) : 0; }
std::int64_t ReproductorRuben::marcos() const { return deck_ ? srb_deck_frames(deck_) : 0; }
bool ReproductorRuben::sonando() const { return deck_ && srb_deck_state(deck_) == 1; }

std::int64_t ReproductorRuben::leer(float* destino, std::int64_t marcos, bool sumar) {
  if (!deck_ || !destino || marcos <= 0) return -1;
  return srb_deck_mix_read(deck_, destino, marcos, sumar ? 1 : 0);
}

}  // namespace olp

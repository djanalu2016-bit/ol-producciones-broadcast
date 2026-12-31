#pragma once
// Retransmisión de una emisora de internet: entra al aire como una fuente más.
//
// Corre en su propio hilo: pide el audio, lo decodifica y lo deja listo en una cola. El motor de
// aire sólo saca de esa cola, sin esperar nunca a la red (si la emisora se traba, el aire sigue).
#include <atomic>
#include <cstddef>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace olp {

class RetransmisionAudio {
 public:
  ~RetransmisionAudio();

  // Conecta con la emisora y arranca el hilo. Devuelve false y explica el motivo en 'error'.
  bool abrir(const std::string& url, int timeoutMs, std::string& error);
  void cerrar();
  bool andando() const { return corriendo_; }

  // Título que anuncia la emisora ("Artista - Tema"). Vacío si no anuncia ninguno.
  std::string titulo() const;
  // "conectada", "conectando", "reconectando" o "cortada".
  std::string estado() const;

  // Saca hasta 'fotogramas' estéreo a 44100 ya listos para mezclar. Devuelve cuántos puso.
  int sacar(float* destino, int fotogramas);

 private:
  void hilo();
  void guardar(const float* datos, int fotogramas);  // mete en la cola, ya en 44100 estéreo

  mutable std::mutex candado_;
  std::vector<float> cola_;          // estéreo entrelazado
  size_t colaLeida_ = 0;
  std::string titulo_, estado_ = "cortada";
  std::string url_;
  std::atomic<bool> corriendo_{false};
  std::thread hilo_;
};

}  // namespace olp

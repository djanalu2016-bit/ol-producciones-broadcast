#pragma once
// Codificador MP3 para el aire y la grabación.
// Linux: usa libmp3lame cargada en tiempo de ejecución (dlopen). Si no está instalada, el aire
// sigue corriendo sin codificador y lo avisa; el programa no se cae.
// Windows: pendiente (la versión de Windows sigue siendo la de C#).
#include <functional>
#include <string>
#include <vector>

namespace olp {

class CodificadorMp3 {
 public:
  CodificadorMp3() = default;
  ~CodificadorMp3();
  CodificadorMp3(const CodificadorMp3&) = delete;
  CodificadorMp3& operator=(const CodificadorMp3&) = delete;

  // ¿Se puede codificar en este equipo? Con lame compilada adentro siempre sí; sin ella, solo si
  // está la biblioteca de MP3 del sistema.
  static bool disponible();
  // Qué lame se está usando, para mostrarlo o para dejarlo escrito en los registros.
  static std::string version();

  // Abre el codificador. 'kbps' es el bitrate; 'mono' indica un solo canal.
  bool abrir(int frecuencia, int kbps, bool mono, std::string& error);
  void cerrar();
  bool abierto() const { return lame_ != nullptr; }

  // Entrega los bytes codificados a medida que salen.
  void alSalir(std::function<void(const unsigned char*, int)> f) { salida_ = std::move(f); }

  // Codifica 'cuadros' fotogramas entrelazados en float (-1..1).
  bool escribir(const float* muestras, int cuadros);

  // Cierra la corriente y entrega lo que queda pendiente.
  void terminar();

  long bytesCodificados() const { return bytes_; }

 private:
  void* lame_ = nullptr;        // lame_global_flags*
  void* funciones_ = nullptr;   // tabla cargada de libmp3lame
  int frecuencia_ = 44100;
  bool mono_ = false;
  long bytes_ = 0;
  std::function<void(const unsigned char*, int)> salida_;
  std::vector<short> pcm_;
  std::vector<unsigned char> mp3_;
};

}  // namespace olp

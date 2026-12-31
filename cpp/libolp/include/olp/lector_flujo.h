#pragma once
// Lector del chorro de una emisora de internet (retransmisión).
//
// No hace red: recibe los bytes que llegan y devuelve el audio listo para decodificar.
// Separa tres cosas que vienen mezcladas en el mismo chorro:
//  1. Las cabeceras de la respuesta (HTTP o ICY), que se descartan.
//  2. Los bloques de metadatos de la emisora (icy-metaint), de donde sale el título que suena.
//  3. El audio, que se entrega marco por marco de MP3.
#include <cstddef>
#include <string>
#include <vector>

namespace olp {

class LectorFlujo {
 public:
  // Vuelve todo a cero, para empezar una conexión nueva.
  void reiniciar();

  // Agrega lo que llegó de la red.
  void agregar(const unsigned char* datos, size_t n);

  // Entrega el próximo marco de MP3 completo. Devuelve false si todavía no hay uno entero.
  bool siguienteMarco(std::vector<unsigned char>& marco);

  // Título que anunció la emisora ("Artista - Tema"). Vacío si no anunció ninguno.
  const std::string& titulo() const { return titulo_; }

  // true cuando ya se descartaron las cabeceras y lo que llega es audio o metadatos.
  bool cabecerasListas() const { return cabeceras_; }

  // Cuántos bytes de metadatos anunció la emisora (0 si no anuncia).
  int intervaloMetadatos() const { return metaint_; }

 private:
  bool sacarCabeceras();     // devuelve false si todavía no están completas
  void consumirMetadatos();  // lee un bloque de metadatos si toca

  std::vector<unsigned char> buf_;
  bool cabeceras_ = false;
  int metaint_ = 0;
  int paraMetadatos_ = 0;  // bytes de audio que faltan para el próximo bloque de metadatos
  int faltanMeta_ = 0;     // bytes del bloque de metadatos que todavía no llegaron
  std::string titulo_;
};

}  // namespace olp

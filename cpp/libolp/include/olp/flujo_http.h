#pragma once
// Conexión con una emisora de internet: abre la dirección y va entregando lo que llega.
//
// No interpreta nada: eso lo hace olp::LectorFlujo. Acá solo se abre la conexión y se lee por
// pedazos, sin esperar a que termine (una emisora no termina nunca).
#include <cstddef>
#include <string>
#include <vector>

namespace olp {

class FlujoHttp {
 public:
  ~FlujoHttp();
  // Abre la dirección (http o https). Devuelve false y explica el motivo en 'error'.
  bool abrir(const std::string& url, int timeoutMs, std::string& error);
  // Entrega lo que haya llegado. Devuelve false cuando la conexión se cortó o se cerró.
  bool leer(std::vector<unsigned char>& datos);
  // Cierra la conexión y libera todo.
  void cerrar();
  bool abierto() const { return abierto_; }

 private:
  bool abierto_ = false;
#ifdef _WIN32
  void* internet_ = nullptr;  // HINTERNET de InternetOpen
  void* pedido_ = nullptr;    // HINTERNET de InternetOpenUrl
#else
  int socket_ = -1;
  std::vector<unsigned char> resto_;  // lo que sobró del encabezado, ya listo para entregar
#endif
};

}  // namespace olp

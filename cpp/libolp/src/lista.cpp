#include <olp/lista.h>

namespace olp {
namespace {
const std::string VACIA;
}

void ListaDeReproduccion::poner(const std::vector<std::string>& rutas) {
  rutas_ = rutas;
  indice_ = -1;
  fallos_ = 0;
  seleccion_ = -1;
}

void ListaDeReproduccion::seleccionar(int indice) {
  if (indice < 0 || indice >= (int)rutas_.size()) { seleccion_ = -1; return; }
  seleccion_ = indice;
}

int ListaDeReproduccion::pegar(const std::string& ruta) {
  if (ruta.empty()) return -1;
  // Sin selección: al final. Con selección: justo debajo de la seleccionada.
  const size_t posicion = (seleccion_ >= 0 && seleccion_ < (int)rutas_.size())
                              ? (size_t)seleccion_ + 1
                              : rutas_.size();
  rutas_.insert(rutas_.begin() + (long)posicion, ruta);
  if (indice_ >= (int)posicion) indice_++;  // lo que sonaba se corre una posición
  seleccion_ = (int)posicion;               // lo pegado queda seleccionado
  return (int)posicion;
}

void ListaDeReproduccion::agregar(const std::string& ruta) {
  if (ruta.empty()) return;
  rutas_.push_back(ruta);
}

bool ListaDeReproduccion::quitar(size_t indice) {
  if (indice >= rutas_.size()) return false;
  rutas_.erase(rutas_.begin() + (long)indice);
  if (seleccion_ == (int)indice) seleccion_ = -1;
  else if (seleccion_ > (int)indice) seleccion_--;
  if ((int)indice < indice_) indice_--;          // lo que estaba antes del actual se corre
  else if ((int)indice == indice_) {             // se sacó el que sonaba: queda el de la misma posición
    if (rutas_.empty()) indice_ = -1;
    else if (indice_ >= (int)rutas_.size()) indice_ = (int)rutas_.size() - 1;
  }
  if (rutas_.empty()) { indice_ = -1; fallos_ = 0; }
  return true;
}

void ListaDeReproduccion::vaciar() {
  rutas_.clear();
  indice_ = -1;
  fallos_ = 0;
  seleccion_ = -1;
}

const std::string& ListaDeReproduccion::actual() const {
  if (indice_ < 0 || indice_ >= (int)rutas_.size()) return VACIA;
  return rutas_[(size_t)indice_];
}

bool ListaDeReproduccion::empezar() {
  if (rutas_.empty()) { indice_ = -1; return false; }
  indice_ = 0;
  fallos_ = 0;
  return true;
}

bool ListaDeReproduccion::siguiente(bool porFallo) {
  if (rutas_.empty()) return false;
  if (porFallo) {
    fallos_++;
    // Si ya fallaron tantas seguidas como pistas hay, se planta.
    if (fallos_ >= (int)rutas_.size()) return false;
  } else {
    fallos_ = 0;
  }
  if (indice_ < 0) { indice_ = 0; return true; }
  if (indice_ + 1 < (int)rutas_.size()) { indice_++; return true; }
  if (repeticion_ == Repeticion::Toda) { indice_ = 0; return true; }
  return false;   // se terminó la lista y no hay repetición
}

bool ListaDeReproduccion::terminoLaPista(bool porFallo) {
  if (rutas_.empty()) return false;
  if (repeticion_ == Repeticion::Una && !porFallo) { fallos_ = 0; return indice_ >= 0; }
  return siguiente(porFallo);
}

bool ListaDeReproduccion::anterior() {
  if (rutas_.empty()) return false;
  fallos_ = 0;
  if (indice_ > 0) { indice_--; return true; }
  if (repeticion_ == Repeticion::Toda) { indice_ = (int)rutas_.size() - 1; return true; }
  if (indice_ < 0) { indice_ = 0; return true; }
  return false;
}

bool ListaDeReproduccion::irA(size_t indice) {
  if (indice >= rutas_.size()) return false;
  indice_ = (int)indice;
  fallos_ = 0;
  return true;
}

}  // namespace olp

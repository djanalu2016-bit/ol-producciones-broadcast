#pragma once
// Lista de reproducción con "siguiente" automático. Es lógica pura: guarda rutas y decide cuál
// toca. Abrir el archivo y saber si falló es de quien la use, que después avisa con siguiente(true).
//
// Sirve igual para el motor, para el panel y para el Broadcaster: la lista no toca placa ni
// archivos.
#include <cstddef>
#include <string>
#include <vector>

namespace olp {

enum class Repeticion { Ninguna, Toda, Una };

class ListaDeReproduccion {
 public:
  void poner(const std::vector<std::string>& rutas);
  void agregar(const std::string& ruta);
  bool quitar(size_t indice);
  void vaciar();

  size_t cantidad() const { return rutas_.size(); }
  bool vacia() const { return rutas_.empty(); }
  const std::string& actual() const;   // vacío si no hay actual
  int indice() const { return indice_; }  // -1 si todavía no hay actual
  std::vector<std::string> rutas() const { return rutas_; }

  // Arranca por la primera. Devuelve false si la lista está vacía.
  bool empezar();
  // Pasa a la siguiente. Con porFallo en verdadero salta la que falló y, si fallan todas seguidas,
  // se planta para no quedar dando vueltas sobre archivos rotos.
  bool siguiente(bool porFallo = false);
  // Qué poner cuando la pista actual termina sola: con repetir una vuelve la misma; si no, es
  // como siguiente(). El salto manual del operador va siempre por siguiente(), que avanza igual.
  bool terminoLaPista(bool porFallo = false);
  bool anterior();
  bool irA(size_t indice);

  // Selección: es lo que la ventana marca en la lista. Pegar una pista la pone debajo de la
  // seleccionada; si no hay selección, la agrega al final (y Escape limpia la selección).
  int seleccion() const { return seleccion_; }        // -1 si no hay nada seleccionado
  void seleccionar(int indice);                        // fuera de rango limpia la selección
  void limpiarSeleccion() { seleccion_ = -1; }
  // Pega una ruta: debajo de la seleccionada si hay selección, al final si no la hay.
  // Devuelve la posición donde quedó, o -1 si la ruta estaba vacía.
  int pegar(const std::string& ruta);

  void repeticion(Repeticion r) { repeticion_ = r; }
  Repeticion repeticion() const { return repeticion_; }

  int fallosSeguidos() const { return fallos_; }
  void reiniciarFallos() { fallos_ = 0; }

 private:
  std::vector<std::string> rutas_;
  int indice_ = -1;
  Repeticion repeticion_ = Repeticion::Ninguna;
  int fallos_ = 0;
  int seleccion_ = -1;
};

}  // namespace olp

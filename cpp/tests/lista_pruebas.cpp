// Pruebas de la lista de reproducción con siguiente automático. Lógica pura: no toca archivos.
#include <olp/lista.h>

#include <cstdio>

static int fallidas = 0;
static int total = 0;

#define VERIF(cond, texto)                 \
  do {                                     \
    total++;                               \
    if (!(cond)) {                         \
      fallidas++;                          \
      std::printf("  FALLA: %s\n", texto); \
    }                                      \
  } while (0)

static olp::ListaDeReproduccion conTres() {
  olp::ListaDeReproduccion l;
  l.poner({"a.mp3", "b.mp3", "c.mp3"});
  return l;
}

static void basico() {
  olp::ListaDeReproduccion l;
  VERIF(l.vacia() && l.cantidad() == 0, "arranca vacía");
  VERIF(!l.empezar(), "empezar en una lista vacía no hace nada");
  VERIF(!l.siguiente(), "siguiente en una lista vacía tampoco");
  VERIF(l.actual().empty() && l.indice() == -1, "sin actual no hay índice");

  l.agregar("uno.mp3");
  l.agregar("dos.mp3");
  VERIF(l.cantidad() == 2, "agregar suma");
  l.agregar("");
  VERIF(l.cantidad() == 2, "una ruta vacía no entra");
}

static void recorrido() {
  olp::ListaDeReproduccion l = conTres();
  VERIF(l.empezar(), "empezar con pistas devuelve verdadero");
  VERIF(l.actual() == "a.mp3" && l.indice() == 0, "arranca por la primera");
  VERIF(l.siguiente() && l.actual() == "b.mp3", "siguiente pasa a la segunda");
  VERIF(l.siguiente() && l.actual() == "c.mp3", "y a la tercera");
  VERIF(!l.siguiente(), "al final de la lista sin repetición se planta");
  VERIF(l.actual() == "c.mp3", "y se queda en la última, no se sale");
}

static void repeticiones() {
  olp::ListaDeReproduccion l = conTres();
  l.repeticion(olp::Repeticion::Toda);
  l.empezar();
  l.siguiente();
  l.siguiente();
  VERIF(l.actual() == "c.mp3", "llega al final");
  VERIF(l.siguiente() && l.actual() == "a.mp3", "con repetir toda vuelve a la primera");

  olp::ListaDeReproduccion u = conTres();
  u.repeticion(olp::Repeticion::Una);
  u.empezar();
  VERIF(u.siguiente() && u.actual() == "b.mp3", "el salto manual avanza aunque esté repetir una");
  VERIF(u.terminoLaPista() && u.actual() == "b.mp3", "al terminar sola, con repetir una vuelve la misma");
  VERIF(u.terminoLaPista() && u.actual() == "b.mp3", "y sigue sonando la misma");
  VERIF(u.siguiente() && u.actual() == "c.mp3", "y el operador puede saltear cuando quiera");
}

static void haciaAtras() {
  olp::ListaDeReproduccion l = conTres();
  l.empezar();
  l.siguiente();
  VERIF(l.anterior() && l.actual() == "a.mp3", "anterior vuelve a la primera");
  VERIF(!l.anterior(), "en la primera sin repetición no hay anterior");
  VERIF(l.actual() == "a.mp3", "y se queda ahí");

  olp::ListaDeReproduccion r = conTres();
  r.repeticion(olp::Repeticion::Toda);
  r.empezar();
  VERIF(r.anterior() && r.actual() == "c.mp3", "con repetir toda, anterior da la vuelta al final");
}

static void saltarPorFallo() {
  olp::ListaDeReproduccion l = conTres();
  l.empezar();
  VERIF(l.siguiente(true) && l.actual() == "b.mp3", "si falla una, pasa a la siguiente");
  VERIF(l.fallosSeguidos() == 1, "cuenta el fallo");
  VERIF(l.siguiente(true) && l.actual() == "c.mp3", "y al siguiente fallo, a la otra");
  VERIF(!l.siguiente(true), "cuando fallaron todas seguidas se planta");
  VERIF(l.fallosSeguidos() == 3, "tres fallos seguidos con tres pistas");

  olp::ListaDeReproduccion u = conTres();
  u.repeticion(olp::Repeticion::Una);
  u.empezar();
  VERIF(u.terminoLaPista(true) && u.actual() == "b.mp3", "con repetir una, una pista rota igual se saltea");
  VERIF(u.terminoLaPista(true) && u.actual() == "c.mp3", "y sigue saltando");

  olp::ListaDeReproduccion v = conTres();
  v.empezar();
  v.siguiente(true);
  VERIF(v.fallosSeguidos() == 1, "un fallo queda contado");
  v.siguiente();
  VERIF(v.fallosSeguidos() == 0, "avanzar bien limpia la cuenta de fallos");
}

static void quitarEIrA() {
  olp::ListaDeReproduccion l = conTres();
  l.empezar();
  l.siguiente();  // en b
  VERIF(l.quitar(0), "se puede quitar la primera");
  VERIF(l.actual() == "b.mp3" && l.indice() == 0, "el actual sigue siendo el mismo archivo");
  VERIF(l.quitar(1), "se puede quitar la última");
  VERIF(l.cantidad() == 1 && l.actual() == "b.mp3", "queda solo el actual");
  VERIF(!l.quitar(5), "quitar fuera de rango no rompe");
  VERIF(l.quitar(0), "se puede quitar el que suena");
  VERIF(l.vacia() && l.indice() == -1, "lista vacía después de sacar todo");

  olp::ListaDeReproduccion r = conTres();
  VERIF(r.irA(2) && r.actual() == "c.mp3", "ir a una posición salta directo");
  VERIF(!r.irA(9), "ir a una posición que no existe no rompe");
  VERIF(r.actual() == "c.mp3", "y no cambia el actual");

  olp::ListaDeReproduccion t = conTres();
  t.empezar();
  t.siguiente();
  t.siguiente();  // en c, la última
  VERIF(t.quitar(2), "se puede quitar la última estando en ella");
  VERIF(t.indice() == 1 && t.actual() == "b.mp3", "el actual pasa a la anterior disponible");
}

static void reponer() {
  olp::ListaDeReproduccion l = conTres();
  l.empezar();
  l.siguiente();
  l.poner({"x.mp3", "y.mp3"});
  VERIF(l.indice() == -1 && l.cantidad() == 2, "poner una lista nueva reinicia el actual");
  VERIF(l.empezar() && l.actual() == "x.mp3", "y se puede arrancar de nuevo");
  l.vaciar();
  VERIF(l.vacia() && l.indice() == -1, "vaciar deja todo en cero");
}

// Pegar debajo de la pista seleccionada (sugerencia de Ashley) y Escape que limpia la selección.
static void pegarDebajo() {
  olp::ListaDeReproduccion l = conTres();  // a, b, c
  VERIF(l.seleccion() == -1, "sin seleccionar no hay selección");
  int donde = l.pegar("d.mp3");
  VERIF(donde == 3 && l.cantidad() == 4 && l.rutas()[3] == "d.mp3", "sin selección, pegar agrega al final");
  VERIF(l.seleccion() == 3, "lo pegado queda seleccionado");

  l.seleccionar(1);  // b
  donde = l.pegar("e.mp3");
  VERIF(donde == 2, "con selección, pegar entra justo debajo");
  VERIF(l.rutas().size() == 5 && l.rutas()[1] == "b.mp3" && l.rutas()[2] == "e.mp3" && l.rutas()[3] == "c.mp3",
        "el orden queda a, b, e, c, d");

  l.limpiarSeleccion();  // Escape
  VERIF(l.seleccion() == -1, "Escape limpia la selección");
  donde = l.pegar("f.mp3");
  VERIF(donde == 5 && l.rutas()[5] == "f.mp3", "después de Escape, pegar vuelve a agregar al final");
}

static void pegarNoDescolocaLoQueSuena() {
  olp::ListaDeReproduccion l = conTres();  // a, b, c
  l.empezar();
  l.siguiente();  // suena b (índice 1)
  l.seleccionar(0);  // se selecciona a
  l.pegar("n.mp3");  // entra en la posición 1
  VERIF(l.actual() == "b.mp3", "lo que suena sigue siendo b después de pegar arriba");
  VERIF(l.indice() == 2, "y su índice se corrió a 2");
  l.seleccionar(99);
  VERIF(l.seleccion() == -1, "seleccionar fuera de rango limpia la selección");
  VERIF(l.pegar("") == -1, "pegar vacío no hace nada");
}

int main() {
  basico();
  recorrido();
  repeticiones();
  haciaAtras();
  saltarPorFallo();
  quitarEIrA();
  reponer();
  pegarDebajo();
  pegarNoDescolocaLoQueSuena();
  std::printf("%d pruebas, %d fallidas\n", total, fallidas);
  return fallidas == 0 ? 0 : 1;
}

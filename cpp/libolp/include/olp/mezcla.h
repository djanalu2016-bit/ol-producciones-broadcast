#pragma once
// Mezcla y fundidos como funciones puras: reciben muestras y devuelven muestras. Nada de placa, de
// ventana ni de sistema operativo, así se prueban en cualquier máquina y sirven igual para Linux o
// para Windows, viva donde viva el mezclador.
#include <cstddef>

namespace olp {

// Ganancia de un nivel en decibeles. -6 dB es casi la mitad, 0 dB es uno, -infinito es silencio.
float deDb(float db);
float aDb(float ganancia);

enum class Curva { Lineal, IgualPotencia };

// Punto de la curva de fundido en t de 0 a 1. Con IgualPotencia la suma de los cuadrados de la
// salida y la entrada da uno, que es lo que evita el hueco de volumen en medio de un cruce.
float puntoDeFundido(Curva curva, float t);

// Multiplica en el lugar por un fundido que va de la ganancia inicial a la final, repartido en las
// n muestras. La primera muestra lleva la ganancia inicial y la ultima la final.
void aplicarFundido(float* muestras, size_t n, float desde, float hasta, Curva curva);

// Cruce entre dos señales: deja en a el resultado de apagar a y encender b, con la misma curva.
void cruzar(float* a, const float* b, size_t n, Curva curva);

// Suma una fuente a un destino con su ganancia.
void sumar(float* destino, const float* fuente, size_t n, float ganancia);

// Pico absoluto de un bloque.
float picoDe(const float* muestras, size_t n);

// Limitador de pico sin anticipación: por encima del techo, recorta. Devuelve cuántas muestras
// tocó, que es lo que interesa para saber si la emisión venía saturada.
size_t limitar(float* muestras, size_t n, float techo);

// Atenuador por voz: baja la música cuando alguien habla y la sube cuando calla, con su velocidad.
// Es una máquina de estado chica y pura: se le da el tiempo que pasó y devuelve la ganancia.
struct Atenuador {
  float nivelDb = 0.0f;          // ganancia de ahora
  float objetivoDb = 0.0f;       // a dónde tiene que llegar
  float bajadaDbPorSeg = 12.0f;  // qué tan rápido baja
  float subidaDbPorSeg = 4.0f;   // qué tan rápido sube

  void irA(float db);
  // Avanza el tiempo pedido y devuelve la ganancia lineal de este bloque.
  float avanzar(float segundos);
};

}  // namespace olp

#pragma once
// Registro de arranque: deja escrito qué pasó en cada paso, para que un cierre sin aviso no quede
// sin explicación. Va a la carpeta de la app, en un archivo de texto, y nunca borra lo anterior sin
// dejar una copia (cuando crece, se guarda como .anterior).
#include <string>

namespace olp {

// Abre el registro del arranque. Se llama una sola vez, al principio de todo.
void abrirRegistro();
// Escribe una línea con la hora. Si el registro no se pudo abrir, no hace nada.
void anotar(const std::string& texto);
void anotar(const std::wstring& texto);
// Ruta del archivo de registro (para poder decirla en un aviso).
std::string rutaDelRegistro();

// Anota una falla con lo que hace falta para encontrarla: el código, la dirección donde ocurrió,
// cuánto lejos del comienzo del programa está (el desplazamiento) y la pila de llamadas.
void anotarFalla(unsigned long codigo, const void* donde, const void* base,
                 const void* const* pila, int cuantos);

// Igual que anotarFalla pero SIN capturar ni escribir la pila: sólo el código, la dirección y el
// desplazamiento. Es lo único que se puede hacer en el primer aviso de una falla sin riesgo de
// trabarse (capturar la pila necesita el candado del cargador de Windows, y si la falla ocurrió
// teniéndolo tomado, el hilo queda trabado para siempre).
void anotarFallaSinPila(unsigned long codigo, const void* donde, const void* base);
// Escribe una pila ya capturada. Se llama aparte, cuando ya quedó anotada la falla.
void anotarPila(const void* const* pila, int cuantos, const void* base);

// Deja marcado qué está haciendo el programa en este momento. Si algo se cae, la falla se anota
// junto con este paso, que dice dónde estaba parado aunque no haya símbolos.
void pasoActual(const char* texto);
// El paso de cada hilo por separado: si la interfaz se traba, se sabe qué estaba haciendo el audio
// y viceversa. Es lo que permite distinguir un cuelgue de una carrera.
void pasoInterfaz(const char* texto);
void pasoAudio(const char* texto);

// Latido de la interfaz: la ventana principal y la Configuración avisan que están atendiendo
// mensajes. El vigilante mira esto para saber si la interfaz se colgó de verdad.
void latir();
// Cuántos milisegundos pasaron desde el último latido (0 si nunca latió).
unsigned long milisegundosSinLatido();

}  // namespace olp

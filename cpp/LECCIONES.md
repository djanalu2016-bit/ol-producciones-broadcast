# Lecciones de la línea C#, para no repetirlas en el port

Cada vez que aparece un defecto en la app de C# que Ana usa al aire, se anota acá: qué pasó, qué hay que hacer distinto en el port y cómo se comprueba. La app de C# se sigue corrigiendo y publicando; esto es la señal para el port.

## 1. Configuración quedó con una sola pestaña (1.0.60, reportado por Ana)
Qué pasó: al mover el Planificador dentro de Ajustes se agregó una pestaña de más y el juego de pestañas se rearmaba vaciándolo y volviéndolo a llenar. En su máquina la ventana mostró una sola pestaña.
Qué hacer en el port: las secciones de Configuración se crean una sola vez, en orden, y no se vacía nunca el juego de pestañas para reordenar. Si una sección falla al armarse, se muestra su pestaña con el aviso de que no cargó y las demás siguen.
Cómo se comprueba: prueba automática que arma la ventana y cuenta las secciones, y que fuerza un fallo en una sección para verificar que las otras cuatro siguen ahí.

## 2. El Planificador es ventana aparte
Qué pasó: se lo metió como pestaña de Configuración y se rompió la ventana.
Qué hacer en el port: el Planificador de eventos es su propia ventana, se abre con Control más E y con F2, y no vive dentro de Configuración.
Cómo se comprueba: al abrir Configuración no aparece ninguna pestaña llamada Planificador, y Control más E y F2 abren la ventana.

## 3. Las líneas de entrada no se abren solas al arrancar (1.0.62)
Qué pasó: las cuatro líneas arrancaban abiertas y con el dispositivo de audio tomado, sin que Ana las abriera.
Qué hacer en el port: al arrancar, las líneas están cerradas y su dispositivo no se abre. Se abren solo cuando se abren a mano, y al cerrarlas se cierra el dispositivo. No se recuerda el estado entre arranques.
Cómo se comprueba: al iniciar, ninguna línea tiene dispositivo abierto ni figura al aire; al abrir una, se abre su dispositivo; al cerrarla, se cierra.

## 4. Reordenar no es borrar
Qué pasó: el orden final de las pestañas se aplicaba vaciando la colección y volviéndola a llenar, que es frágil.
Qué hacer en el port: para ordenar, mover cada elemento a su posición. Nunca vaciar la colección.
Cómo se comprueba: prueba que arma, reordena y verifica que la cantidad de secciones no cambió.

## 5. Avisos: solo por el lector de pantalla
Regla de Ana: la app no usa voz propia. Nada de SAPI ni sintetizador interno. Habla por NVDA cuando está abierto; si no hay lector, no habla.
Cómo se comprueba: con y sin lector activo, el comportamiento cambia; nunca suena una voz propia.

## 6. Decir siempre cómo se verificó
Un informe tiene que distinguir lo que se leyó en el código de lo que se ejecutó. Si no se ejecutó en Windows con NVDA, se dice. Reportar como hecho algo que solo se leyó terminó en una corrección que no funcionó en la máquina de Ana.

## 7. No publicar con el código más viejo que el instalador
Antes de publicar, el código compilado tiene que ser al menos tan nuevo como el instalador que se sube. Ya costó un release retirado.

## 8. El sonido aprobado no cambia solo
Cadena de Ana: menos 14 LUFS de sonoridad, un solo limitador de pico real, sin control automático de ganancia. Cualquier etapa nueva entra apagada de fábrica y avisada.

## 9. Compilar el port desde Linux (arreglo de hoy)
El archivo de toolchain de Zig no funciona tal cual con CMake, porque no acepta una lista con punto y coma como compilador. Hay que usar dos guiones que envuelvan a Zig: `toolchain/zigcc.sh` y `toolchain/zigcxx.sh`, y apuntar `CMAKE_C_COMPILER` y `CMAKE_CXX_COMPILER` a ellos.
Cómo se comprueba: `cmake -S cpp -B build -DCMAKE_TOOLCHAIN_FILE=cpp/toolchain/zig-windows-x64.cmake && cmake --build build` termina con los tres ejecutables para Windows, incluido OlProduccionesBroadcast.exe.

## 10. Las secciones de Configuración se crean primero, vacías, y después se llenan
Qué pasó: la ventana de Configuración creaba cada pestaña a medida que armaba su contenido, y al final movía unas adentro de otras y sacaba las que quedaban vacías. Con una excepción en el medio, la ventana quedaba con una sola pestaña (1.0.60) o con cuatro (1.0.62).
Qué hacer en el port: crear las cinco secciones de primer nivel antes de llenar ninguna, en su orden, y llenar cada una dentro de su propia protección. Nada de mover pestañas de un nivel a otro ni de sacarlas después de crearlas.
Cómo se comprueba: provocar un error a propósito en el llenado de una sección y verificar que las cinco siguen existiendo, que la rota avisa y que el detalle queda anotado con fecha, hora y nombre de sección.

## 11. La hora que dispara eventos es la corregida, no la del sistema
Qué pasó: se agregó corrección de hora por NTP sin tocar el reloj de Windows. En C# el Planificador ya tenía una fuente de hora intercambiable, y los avisos horarios y las franjas de grabación usan la misma hora corregida.
Qué hacer en el port: cualquier lugar que lea la hora del sistema para disparar un evento, un aviso o una franja de grabación tiene que leer la hora corregida. Un DateTime.Now nuevo en la lógica de programación es un defecto, no un detalle.
Cómo se comprueba: poner una corrección grande a propósito y verificar que los eventos se disparan con la hora corregida y que el reloj de Windows no cambió.

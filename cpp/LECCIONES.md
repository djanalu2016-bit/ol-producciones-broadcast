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

## 12. La salida de sonido no puede hacer caer el aire
Qué pasó: el núcleo mezclaba pero no entregaba el audio a nadie. Al agregar la salida por ALSA (libasound cargada con dlopen, sin exigir encabezados al compilar), se decidió que si no hay placa, la placa está ocupada o la biblioteca no está instalada, el aire tiene que seguir corriendo y dejarlo anotado, nunca cortarse.
Qué hacer en el port: la salida se abre una vez, se escribe bloque por bloque, y ante un error se reintenta dos veces; si igual falla, el aire sigue sin salida. El archivo de estado dice si hay salida y cuántos cuadros se entregaron.
Cómo se comprueba: `--salida null` (dispositivo virtual de ALSA) tiene que entregar 44100 cuadros por segundo de aire; `--salida` con un nombre inventado tiene que avisar y seguir; con el plugin `file` de ALSA se comprueba que el PCM crudo que sale es exactamente la mezcla, con el pico que informa el estado.

## 13. Formatos de audio: la duración tiene que dar igual que el original
Qué pasó: se agregó lectura de WAV (16, 24 y 32 bits, entero y float), MP3 (minimp3) y OGG Vorbis (stb_vorbis), los dos decodificadores de dominio público incluidos en `third_party` para no depender de nada instalado.
Qué aprender:
- Los WAV de 24 bits suelen venir con formato extensible (0xFFFE) y el formato real está en los primeros bytes del GUID; sin eso se rechazan por error.
- El MP3 trae un silencio del codificador al principio y otro al final. Hay que saltear el primer marco si es solo la etiqueta (Xing/Info) y recortar retardo y relleno de la etiqueta de LAME/Lavc; sin eso cada tema arranca con unos 100 ms de silencio y queda un hueco entre temas.
- Queda una diferencia de unos 24 ms de corrimiento con respecto a ffmpeg en el MP3: la duración final da exacta, el contenido está completo, y no se nota al aire. Anotado, no resuelto.
Cómo se comprueba: `--probar-archivo <ruta>` informa formato, frecuencia y canales originales, duración y pico; `--volcar <ruta.raw>` deja el PCM decodificado para comparar contra el original. Los archivos a 44100 tienen que dar correlación 1.0 sin corrimiento; los de 48000 pasan por el remuestreo cúbico y también dan 1.0; el OGG da 0.999994.

## 14. Codificador MP3: cargado en tiempo de ejecución y sin etiquetas al aire
Qué pasó: se agregó el codificador MP3 usando libmp3lame cargada con dlopen, igual que la salida de sonido: si la biblioteca no está, el aire sigue y lo avisa, no se cae. La versión de C# usa NAudio.Lame; el port no arrastra el paquete, usa la biblioteca del sistema si está.
Qué aprender:
- Al aire no van etiquetas ID3: se apaga la escritura automática. Las etiquetas quedan para los archivos de grabación, si algún día se piden.
- Calidad 2 de LAME, joint stereo, que es el mismo criterio que la versión de C#.
- La grabación en MP3 arranca con el retardo del codificador (unos 87 ms en 6 segundos), porque todavía no se escribe la etiqueta que le dice al reproductor cuánto recortar. La duración queda bien y no se nota, pero está anotado: si Ana graba y edita, conviene escribir esa etiqueta.
Cómo se comprueba: `--grabar-mp3 archivo --kbps 320` graba el aire tal como sale; después se lee con `--probar-archivo` y la duración y el pico tienen que coincidir con lo que informó el estado del aire.

## 15. Emisión al servidor: el aire no se corta si el servidor no contesta
Qué pasó: se agregó la emisión a Icecast 2 y Shoutcast 1. La lógica del pedido y de la respuesta quedó separada de la red (armar el pedido, leer qué contestó el servidor, estado y espera entre reintentos), y la conexión real va en `ConexionEmision`. Es la misma lógica que usa el motor compartido (libcomun), así no hay dos maneras distintas de emitir.
Qué aprender:
- Icecast 2 se pide con `PUT /montaje`, autenticación básica, `ice-public`, `ice-bitrate` y `Expect: 100-continue`. Shoutcast 1 con `SOURCE / HTTP/1.0` y las cabeceras `icy-*`.
- Un 401 o 403 es clave rechazada y no se reintenta: reintentar con la misma clave solo suma intentos fallidos en el servidor. Se avisa y se queda así.
- Si la conexión se corta a mitad de emisión, el aire sigue sonando: se cierra la conexión, se anota «cortada» y se vuelve a intentar cada cinco segundos como mucho. Nunca se detiene la mezcla por un problema de red.
- En Windows hace falta `ws2_32` para los sockets, y `WSAStartup` una sola vez.
Cómo se comprueba: `tools/servidor-de-prueba.py` (del paquete libcomun) se hace pasar por Icecast o Shoutcast y guarda lo que recibe. Con `--emitir 127.0.0.1:8123 --clave secreto` tienen que llegar unos 192 kbps por segundo de aire y el archivo recibido tiene que ser un MP3 válido; con la clave equivocada el servidor tiene que rechazar y el aire tiene que terminar igual.

## 17. El estándar de audio, aplicado en la cadena de aire (23 de diciembre)
Qué pasó: el núcleo mezclaba y recortaba a ±1 sin más. Ahora pasa todo por la cadena de aire del motor: mezcla, sonoridad del programa a -14 LUFS, y un solo limitador con techo de pico real de -1,5 dBTP. Sin control automático por fuente y sin AGC: el ajuste es del programa entero, lento (0,5 dB por segundo) y con rango acotado.
Qué aprender:
- El volumen general va ANTES de la cadena. Si va después, la sonoridad final no se cumple: con el volumen al 80 % el aire salía 1,9 LU por debajo del objetivo. Con la cadena encendida, el volumen no cambia el volumen final; cambia cuánto trabaja la cadena.
- El estado del aire ahora informa sonoridad integrada, pico real, cuánto está ajustando y cuánto está limitando. Sin eso no se puede comprobar nada.
Cómo se comprueba: grabar el aire con `--grabar-mp3` y medirlo con `ffmpeg -filter_complex ebur128=peak=true`. Con material normal tiene que dar -14,0 LUFS (dio -14,0 contra -13,97 del medidor propio). Con material muy caliente el pico real queda en el techo (-1,53 dBTP) y la sonoridad tarda más en asentarse por lo lento del ajuste: quedó en -10,6 después de tres minutos, y es lo esperado del ajuste lento, no un defecto del limitador.

## 18. El volumen general es del monitor, no del aire (23 de diciembre)
Qué pasó: primero el volumen general iba después de la cadena y el aire salía 1,9 LU por debajo del objetivo; después lo puse antes y el estándar se cumplía pero el fader no hacía nada útil. Decisión de Main: el fader es el monitor, o sea lo que se escucha en el estudio, y no puede cambiar lo que sale al aire. Y no se agrega ningún otro control que altere el nivel del aire.
Qué hacer en el port: la cadena entrega el aire tal cual (emisión y grabación toman su salida sin tocar). El monitor se aplica solo a la salida del dispositivo de sonido, con su propio nivel (--monitor N en el núcleo; en la ventana va como "Monitor" en la pantalla y en el nombre accesible).
Cómo se comprueba: con el monitor al 40 % el aire grabado sigue midiendo -13,9 LUFS y la salida del dispositivo queda unos 8 dB más abajo (40 % es -7,96 dB). Si el monitor cambia la medición del aire, está mal puesto.

## 19. Avisar que actualizar corta la transmisión (23 de diciembre)
Qué pasó: el aviso que pide confirmar una actualización no decía que instalar corta el aire. Se confirma a ciegas y eso puede cortar la transmisión sin aviso. Pedido de Main: el aviso tiene que decirlo, y también cuánto dura la interrupción si se sabe.
Qué se hizo: en el programa (C#, que es el que hoy se publica) el aviso de actualización, el anuncio del lector de pantalla y el panel de "Buscar actualizaciones" ahora dicen que la transmisión se corta unos segundos mientras el programa se cierra y se vuelve a abrir, y aconsejan posponer si se está al aire. En el instalador, si el programa está abierto y no viene en modo silencioso, pregunta antes de cerrarlo y avisa lo mismo.
Qué falta en el port: su actualizador (libolp/updater.cpp) todavía no tiene texto para el usuario porque no hay ventana. Cuando la haya, el aviso de actualización tiene que decir exactamente lo mismo: que instalar corta la transmisión unos segundos y que conviene posponer si se está al aire.
Cómo se comprueba: compilar el programa y el instalador (los dos compilan sin errores) y mirar el texto del aviso; no hay forma de probar la ventana acá sin Windows.

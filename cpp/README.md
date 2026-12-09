# Ol Producciones, port a C++ (en construcción)

Esta carpeta (`cpp/`) es el port a C++ de las aplicaciones de escritorio de Ol Producciones. **Las versiones oficiales siguen siendo las de C#** (carpeta `src`). Nada de aquí se publica como oficial hasta igualar todas las funciones de la versión actual y probarse en un PC con NVDA. No toca `version-windows.json`.

Código original. Licencia: Todos los derechos reservados, titulares Osvaldo Luis Ortiz Martínez y Ana Lucía Núñez Iza, en nombre de Ol Producciones.

## Estructura
- `libolp/`: biblioteca común reutilizable por todas las apps (JSON, configuración compatible con el ajustes.json de C#, actualizador, accesibilidad, base del motor de audio).
- `apps/broadcast/`: Ol Producciones Broadcast.
- `tests/`: pruebas de lógica sin dispositivo ni ventana.
- `toolchain/`: compilación cruzada a Windows desde Linux con Zig.
- Pendientes de portar con la misma biblioteca: Región Latina Windows (radios y TV ya tienen sus apps/radios y apps/tv). Ol Producciones Editor y Mix los porta el equipo de Osvaldo, con un motor de audio C++ en DLL que se compartirá: `libolp` debe poder usar esa DLL (interfaz C estable `olp_audio_*`) en lugar de su motor propio, por eso el motor se accede solo por `include/olp/audio_engine.h`.

## Compilar
Linux con Zig: `pip install ziglang`, luego
`cmake -S cpp -B build -DCMAKE_TOOLCHAIN_FILE=cpp/toolchain/zig-windows-x64.cmake && cmake --build build`
Windows: Visual Studio o MinGW con CMake.

## Estado
- procesador de audio (EQ 5 bandas, compresor, limitador; paridad con C# 1.0.34): hecho en `include/olp/procesador_audio.h`, probado con g++ con los mismos resultados que C#; falta conectarlo al motor y a la ventana.
- Sin coro ni flanger (quitados en C# 1.0.35 a petición de Ana): el port C++ no los incluye. Efectos de canal: compuerta, eco y reverb.
- Paridad 1.0.36: sin monitor de niveles (ni pantalla ni voz) ni pestaña Picos; avisos de picos, umbral y protección automática en Configuración > Sistema; los botones Aceptar y Cancelar tienen solo ese nombre accesible, sin descripción.
- Paridad 1.0.37: los avisos hablados salen solo por el lector de pantalla (NVDA por su API y notificación UIA); sin sintetizador propio (no usar SAPI ni voz de respaldo).
- Paridad 1.0.38: micrófono con ganancia 0 a 150 % y preamplificación -24 a +24 dB; volúmenes de salida accesibles como "Volumen de Master 1 en porcentaje"; salidas Master 1/2 y Monitor 1/2 con Activar, dispositivo, volumen y silenciar al abrir micrófono (Master); enrutado por salida; preescucha con dispositivo y volumen. Sin medidores ni coro/flanger.
- Paridad 1.0.43d: el programa se renombra "Ol Producciones Broadcaster" (Ana, 77767748 y 77771063): títulos de ventanas, anuncio hablado al abrir ("Iniciando Ol Producciones Broadcaster"), textos del instalador, Product del ensamblado, acerca, tutorial y menús. Sin cambiar: nombre del instalador y del exe, URL de descarga, repo, carpeta de instalación, accesos directos, carpeta AppData ni claves de registro, para no romper la autoactualización ni los ajustes ya guardados.
- Paridad 1.0.43c: Entradas queda con las sub-pestañas Micrófonos y Líneas de Entrada (capturas 15 a 19). Cada Micrófono 1 a 4 y cada Línea 1 a 4 tiene su propia pestaña con, en este orden: Entrada de Audio (dispositivo), Ganancia (%) deslizador, casilla "Aplicar procesador DSP de canal (Gate, Delay, Reverb, Chorus, Flanger)", casilla "Enviar ... a los encoders", Preamplificación (dB) deslizador -24 a +24, fila Efectos dedicados con botones Ajustar Gate/Delay/Reverb/Chorus/Flanger, y en las líneas además el botón ancho "Configurar detector DTMF y MF". Debajo, botón ancho "Actualizar dispositivos de audio" (también refresca las listas de dispositivos de entrada y reaplica micros y líneas). Nuevos efectos de canal chorus y flanger (línea de retardo modulada por LFO, clase ModFx), en micrófonos y líneas. Cada línea 1 a 4 puede tener dispositivo de captura propio (opción Sin dispositivo): crea una fuente fija llamada "Línea N" que ocupa las posiciones 0 a 3 del mezclador de entradas (atajos Control+Mayús+5 a 8, como antes), no se guarda como fuente normal. Las líneas ganan ganancia 0 a 150 % (GainLinea en el mezclador). Defaults de enrutado por salida según capturas: Master 1 = Mic 4 + Línea 1 + Línea 4 + Delay + Reverb + VST; Master 2 = todo menos VST; Monitor 1 = Mic 4 + Líneas 1 a 4; Monitor 2 = Mic 1 + Mic 4 + Línea 4 + VST. En Micrófonos queda la pestaña extra Abrir y cerrar al final, y en Líneas de Entrada las pestañas extra Fuentes y retransmisión y Tonos DTMF (contenido nuestro que las capturas no muestran). La casilla DSP de canal por defecto va marcada en micrófonos y sin marcar en líneas. Además (voz de Ana): la pestaña Detector de silencio desaparece; sus opciones viven dentro de Fundidos y el detector solo vigila las retransmisiones (RMS de las retransmisiones abiertas en el mezclador de entradas; sin retransmisión abierta no avisa; el archivo de emergencia suena por el Auxiliar).
- Paridad 1.0.43b: estructura de Configuración igual a la del automatizador de Rubén (capturas de Ana): pestañas superiores Sistema, Salidas, Preescucha, Entradas (con Micrófonos y Entradas remotas dentro), Ducking, Encoders, Grabador Local, Locuciones, Fundidos; Sistema lleva Opciones de inicio y actualización, Reproductores (salto de adelantar/retroceder con Control+AvPág/RePág, lista en segundos), Rendimiento y estabilidad (perfil de rendimiento, búfer de reproducción local aplicado a la latencia de salida, prioridad multimedia), Registros (categorías con marcar/desmarcar todo), Accesibilidad (con Lector de pantalla primero), Plugins VST. El volumen general queda en Salidas y los avisos de picos en Opciones de inicio.
- Paridad 1.0.43: Presentador automático (apartado de Configuración > Locuciones): locutores grabados en carpetas, sin voz sintética. Lista [ACTIVO]/[DESACTIVADO] con Espacio para alternar; edición con pestañas Presentación de canciones, Horarios, Mensajes interactivos, Intro de turno, Vamos a la pausa comercial, Vuelta de la pausa y Despedida; niveles como deslizadores en %. Habla por el nuevo canal Voz del motor (baja la música al % elegido, 30 % por defecto) y los mensajes pueden llevar fondo musical (canal Fondo, fundidos manuales por segundo). Presentación por nombre de archivo igual al de la canción (todas o una de cada N); mensajes cada N canciones, al azar o en orden; intro al empezar la franja; aviso de pausa 2 min antes del minuto configurado; vuelta en :00 y :30; despedida en la última pausa del turno. Turno por hora de inicio y fin (cruza medianoche si fin menor que inicio). Los intros automáticos ganan programación: días de la semana y horario opcional por intro (campos 8 a 10 del registro), con validación de choques de día y hora entre intros activas del mismo destino. En Locuciones, Lista de intros se fusiona en el apartado Intros automáticos.
- Paridad 1.0.42: Configuración reorganizada. La pestaña Accesibilidad desaparece y sus opciones (fin de canción, próximo evento, pautas publicitarias) pasan a Sistema, en su propio grupo. Ducking también deja de ser pestaña y pasa a Sistema. Nueva pestaña Locuciones con cuatro apartados: Intros automáticos, Lista de intros, Toks horarios (tok29, tok59, archivo y volumen, antes dentro de Locuciones horarias) y Locuciones horarias. Se quitó el procesador integrado (EQ de 5 bandas, compresor y limitador final) de la mezcla y de Configuración; el procesamiento queda solo con VST, y la página de cadenas VST (antes sin ubicación visible) ahora es un grupo de Sistema. El código del procesador se conserva en procesador-retirado/ por si Ana lo pide de vuelta.
- Paridad 1.0.41: detección del lector activo y aviso hablado por él (NVDA con nvdaControllerClient, JAWS con COM FreedomSci.JawsApi SayString, Window-Eyes con COM GWSpeak.Speak; Narrador, ZoomText, SuperNova y otros con UIA RaiseNotificationEvent o UiaRaiseNotificationEvent); al abrir dice "Iniciando Ol Producciones Broadcast"; sin lector no habla (sin SAPI).
- Paridad 1.0.40: Volumen general y volumen de preescucha también son deslizadores (trackbar con nombre accesible, 0-100, página 10).
- Paridad 1.0.39: volumen de Master 1/2, Monitor 1/2 (0-100) y ganancia de micrófono (0-150) son deslizadores nativos (control trackbar de Win32, TBS_HORZ, paso 1, página 10, Inicio/Fin) con nombre accesible y valor, por ejemplo "Volumen de Master 1 en porcentaje"; en C++ usar msctls_trackbar32 con IAccPropServices para el nombre.
- Stream: eliminado por orden de Ana (repositorio, código y builds); ya no forma parte del plan.
- json, config, updater: hechos y compilan; falta ejecutarlos en Windows (`olp_pruebas`).
- audio_engine: mezcla, ganancias, ducking y picos. Falta la salida de dispositivos (PortAudio), decks, micrófonos, codificadores.
- a11y: nombre accesible para controles con IAccPropServices.
- broadcast: ventana vacía.

## Decisiones (recomendación de Rubén, aplicada por Ana)
Qt Widgets con controles estándar expuestos por UI Automation; PortAudio para dispositivos; VST3 en un programa aparte comunicado por tuberías; locuciones en 12 horas. Orden: mezclador y matemática de audio, planificador y eventos, dispositivos, efectos y VST, ventanas de configuración, al final codificadores y entradas remotas.

## Licencias de terceros (a verificar antes de publicar)
- Qt: LGPL v3, solo con enlace dinámico y sin licencia comercial de pago. Hay que incluir los avisos y las DLL de Qt sin modificar.
- PortAudio: MIT.
- SDK de VST3 (Steinberg): se usará solo si su licencia vigente lo permite con "todos los derechos reservados"; si no, el host VST3 no se hace. No usar JUCE (AGPL/comercial).
- Zig, CMake: solo herramientas de compilación, no se distribuyen.


## Motor de efectos olengine (origen)
El motor de efectos en C++ (filtros IIR, compresor, limitador, duck, convolución, reverb) es de Osvaldo Luis Ortiz Martínez y se publica en el repo público del Editor de Ol Producciones (v0.7.41, carpeta nativo/). Este repo no lo copia. Se integra solo al compilar el instalador, descargándolo o copiándolo desde ese origen, detrás de audio_engine.h. Integración pendiente.

## Paridad 1.0.44 (pendiente en C++)
- Atajos globales nuevos: F2 abre el Planificador de eventos, F3 activa o desactiva los eventos (aviso "Eventos activados / desactivados"), F4 abre el generador de tonos DTMF (tecla y duración; sale mezclado en la emisión, clase GeneradorDtmf) y F5 genera silencio en toda la salida durante los segundos elegidos (puerta en la bomba del mezclador).

## Paridad 1.0.45 (pendiente en C++)
- F4 genera también tonos MF (R1: 700 a 1700 Hz, dígitos 0-9, K y S): la ventanita tiene selector DTMF/MF y la lista de teclas cambia según el tipo (DetectorMf.Frecuencias + GeneradorDtmf de dos frecuencias; Engine.Tono(tecla, ms, mf)). F5 (silencios) sin cambios.

## Paridad 1.0.46 (pendiente en C++)
- Aviso de apertura más fiable: ya no se anuncia en el instante de mostrar la ventana (la notificación UIA podía perderse antes de que el lector se enganchara al proceso); ahora, 2 s después de abrir, se anuncia una sola vez "Iniciando Ol Producciones Broadcaster, versión X, listo." (sustituye al aviso de versión del arranque).

## Paridad 1.0.47 (pendiente en C++)
- El atenuador por voz (tecla M) también vigila las líneas: VoiceActive mira las EntradaRemota abiertas con nivel sobre el umbral, no solo los micrófonos. Abrir una línea activa solo el atenuador y cerrar el último micrófono o línea lo apaga (VozTrasCambio en las cuatro vías: casilla de micrófono, casilla de fuente al aire, Control+Mayúsculas+5-8 y AlternarLinea).

## Paridad 1.0.48 (pendiente en C++)
- La tecla M alterna el atenuador por voz también con el foco en una lista (antes se excluían las listas y no hacía nada ahí) y el aviso hablado es "Atenuador activado." / "Atenuador desactivado.".

## Paridad 1.0.49 (pendiente en C++)
- Pestaña Encoders: botones Exportar a un archivo e Importar desde un archivo (JSON con la lista de encoders). Importar reemplaza la lista previa pregunta, desconecta los encoders en emisión cuya configuración cambió o que ya no existen, y anuncia cuántos se importaron. Las contraseñas van cifradas con DPAPI del usuario, así que solo valen en el mismo usuario de Windows.

## Paridad 1.0.50 (pendiente en C++)
- Corrección: con el reproductor detenido, la lista mostraba la hora del reloj cambiando cada segundo en cada pista y NVDA repetía sin parar la línea seleccionada (el nombre de la canción detenida). Ahora, sin nada en marcha, la columna de hora dice "Detenido" (texto fijo). Con algo sonando, las horas estimadas no cambian.

## Paridad 1.0.51 (pendiente en C++)
- Al arrancar una canción a mano en Principal (Enter, P o el botón Reproducir de la lista), la sintonía que estuviera sonando se detiene sola y se anuncia "Sintonía detenida." (CortaSintoniaSiPrincipal). No se aplica al avance automático ni a Auxiliar: las sintonías disparadas por DTMF o entre canciones siguen sonando.

## Apps oficiales en C++: Ol Producciones Radios y Ol Producciones TV
A petición de Ana (Telegram 82824965, 82856897, 82860338 y 82863245, 9 de diciembre de 2026), las versiones C++ de Radios y TV son las OFICIALES desde el 9 de diciembre de 2026: sustituyen a las C# (que se retiran) y actualizan encima por el mismo mecanismo de siempre (version-windows.json del repo ol-producciones-app; TV usa version-tv.json del mismo repo). El Broadcaster sigue siendo C# oficial hasta que su C++ llegue a paridad.

- `apps/radios/`: Ol Producciones Radios, versión C++ en construcción. Lista alfabética de emisoras leída de `estaciones.json` (copia local incluida por el instalador; si falta, descarga stations.json del repo ol-producciones-app). Teclas: Enter o P reproducen, S detiene, F11 anuncia la emisora en reproducción; barra deslizadora de volumen; barra de estado con nombres accesibles. Audio con Windows Media Foundation (MFPlay).
- `apps/tv/`: Ol Producciones TV, versión C++ en construcción. Catálogo incluido (`catalog.json`, instantánea del que usa la app Android): canales, películas, series, muñequitos y canales de muñequitos, con secciones en cuadro combinado y lista; Enter o P reproducen con video en la ventana (Media Foundation), S detiene, F11 anuncia el título en reproducción.
- Ambas anuncian por el lector de pantalla activo (`libolp/src/voz.cpp`: NVDA por nvdaControllerClient, si no notificación UIA con UiaHostProviderFromHwnd y UiaRaiseNotificationEvent; sin sintetizador propio ni SAPI).
- Descargas de datos por WinINet (`libolp/src/http.cpp`).
- Instaladores nativos net48 propios (mismo instalador simple que Broadcast, sin preguntas, con LICENCIA.txt): `Instalar-Ol-Producciones.exe` (Radios 1.14.0, mismos identificadores que la C#: carpeta %LOCALAPPDATA%\Programs\Ol Producciones, exe OlProducciones.exe, clave de desinstalación OLProducciones, accesos directos iguales, ajustes de %APPDATA%\OlProducciones conservados) e `Instalar-Ol-Producciones-TV.exe` (TV 1.0.0, instalación nueva). Ambos con autoactualización silenciosa: leen su JSON, descargan el instalador, verifican SHA-256 (olp/sha256.h, implementación propia) y lo lanzan con /actualizar.
- Compilan con la cadena Zig; nada probado en Windows real ni con NVDA: la prueba real la hace Ana.

## Advertencia de licencia en el instalador de Broadcast
Detectado (9 de diciembre de 2026): la carpeta `installer/payload-textos/LICENCIA.txt` no estaba copiada en la carga del instalador, así que los instaladores de Broadcast recientes (al menos 1.0.49 a 1.0.51) no incluyen LICENCIA.txt. Pendiente corregirlo en la próxima compilación del instalador de Broadcast. Los instaladores C++ de Radios y TV sí incluyen su LICENCIA.txt.

## 9-dic-2026: se quita el respaldo UIA de los anuncios
Pedido de Ana: el respaldo UIA (UiaRaiseNotificationEvent) hacía hablar al Narrador de Windows y no le gusta. Ahora `olp::hablar` anuncia SOLO por NVDA si está abierto (nvdaControllerClient); si no, no se dice nada. Afecta a Radios (1.14.1), TV (1.0.1) y Grupo Paso Fino Radio (1.0.1). Broadcaster no usa anuncios hablados, no cambia.

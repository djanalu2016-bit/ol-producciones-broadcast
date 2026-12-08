# Procesador de audio retirado (1.0.42)

Ana pidió quitar el procesador integrado (ecualizador de 5 bandas, compresor y limitador final) y dejar solo VST. El código completo se conserva aquí por si lo pide de vuelta: `Procesador.cs` (clases `ProcesadorAudio` y `PresetsProcesador`), tal como estaba en la versión 1.0.41.

Para restaurarlo haría falta, además de devolver este archivo a `src/`:
- En `Engine.cs`: el campo `public readonly ProcesadorAudio Proc = new ProcesadorAudio();` y la llamada `if (Proc.On) Proc.Par(ref v, ref w);` en la mezcla de salida.
- En `AjustesVentana.cs`: la pestaña "Procesador de audio" de Configuración y la línea que leía los ajustes `pa*` al aplicar.

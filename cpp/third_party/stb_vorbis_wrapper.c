// Envoltorio de stb_vorbis (dominio público) para decodificar OGG Vorbis a float entrelazado.
// Se compila como C para no mezclar el decodificador con C++.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "stb_vorbis.c"

// Decodifica un OGG Vorbis completo en memoria. Devuelve un bloque de floats entrelazados que hay
// que liberar con olp_ogg_liberar, o NULL con el motivo en 'error'.
float* olp_ogg_decodificar(const unsigned char* datos, int largo, int* canales, int* hz, long* marcos,
                           char* error, int largoError) {
  if (!datos || largo <= 0) { snprintf(error, largoError, "archivo vacío"); return NULL; }
  int err = 0;
  stb_vorbis* v = stb_vorbis_open_memory(datos, largo, &err, NULL);
  if (!v) { snprintf(error, largoError, "OGG no válido (código %d)", err); return NULL; }

  stb_vorbis_info info = stb_vorbis_get_info(v);
  int ch = info.channels > 0 ? info.channels : 2;
  int total = (int)stb_vorbis_stream_length_in_samples(v);
  if (total <= 0) { stb_vorbis_close(v); snprintf(error, largoError, "no se pudo medir el OGG"); return NULL; }

  float* salida = (float*)malloc(sizeof(float) * (size_t)total * (size_t)ch);
  if (!salida) { stb_vorbis_close(v); snprintf(error, largoError, "sin memoria"); return NULL; }

  int leidos = stb_vorbis_get_samples_float_interleaved(v, ch, salida, total * ch);
  stb_vorbis_close(v);
  if (leidos <= 0) { free(salida); snprintf(error, largoError, "el OGG no dio audio"); return NULL; }

  *canales = ch;
  *hz = (int)info.sample_rate;
  *marcos = leidos;
  return salida;
}

void olp_ogg_liberar(float* datos) { free(datos); }

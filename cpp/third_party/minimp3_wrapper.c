// Envoltorio de minimp3 (CC0, dominio público) para decodificar MP3 a float entrelazado.
// Se compila como C para no mezclar el decodificador con C++.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MINIMP3_IMPLEMENTATION
#define MINIMP3_ONLY_MP3
#include "minimp3.h"

// Decodifica un MP3 completo en memoria. Devuelve un bloque de floats entrelazados que hay que
// liberar con olp_mp3_liberar, o NULL con el motivo en 'error'.
float* olp_mp3_decodificar(const unsigned char* datos, int largo, int* canales, int* hz, long* marcos,
                           char* error, int largoError) {
  if (!datos || largo <= 0) { snprintf(error, largoError, "archivo vacío"); return NULL; }

  // Saltar la etiqueta ID3v2 si está al principio.
  int inicio = 0;
  if (largo > 10 && memcmp(datos, "ID3", 3) == 0) {
    int tam = ((datos[6] & 0x7f) << 21) | ((datos[7] & 0x7f) << 14) | ((datos[8] & 0x7f) << 7) | (datos[9] & 0x7f);
    inicio = 10 + tam;
    if (inicio >= largo) { snprintf(error, largoError, "solo tiene etiqueta, sin audio"); return NULL; }
  }

  mp3dec_t dec;
  mp3dec_init(&dec);

  // El codificador MP3 deja un silencio al principio y otro al final (retardo y relleno), y el
  // primer marco puede ser solo la etiqueta de información (Xing/Info), sin audio.
  // Se descarta ese marco y se recortan retardo y relleno, igual que hacen los reproductores
  // grandes, así la música empieza justo y no queda un hueco entre temas.
  long recorteInicio = 0, recorteFin = 0;
  {
    mp3dec_frame_info_t info;
    memset(&info, 0, sizeof info);
    short tmp[MINIMP3_MAX_SAMPLES_PER_FRAME];
    mp3dec_decode_frame(&dec, datos + inicio, largo - inicio, tmp, &info);
    if (info.frame_bytes > 0) {
      const unsigned char* marco = datos + inicio;
      int bytes = info.frame_bytes;
      int etiqueta = -1;
      for (int k = 0; k + 4 < bytes && k < 200; k++) {
        if (memcmp(marco + k, "Xing", 4) == 0 || memcmp(marco + k, "Info", 4) == 0) { etiqueta = k; break; }
      }
      if (etiqueta >= 0) inicio += bytes;  // ese marco no tiene audio: se saltea
      for (int k = etiqueta >= 0 ? etiqueta : 0; k + 24 < bytes; k++) {
        if (memcmp(marco + k, "LAME", 4) == 0 || memcmp(marco + k, "Lavc", 4) == 0 || memcmp(marco + k, "Lavf", 4) == 0) {
          const unsigned char* d = marco + k + 21;
          recorteInicio = ((long)d[0] << 4) | ((long)d[1] >> 4);
          recorteFin = (((long)d[1] & 0x0F) << 8) | (long)d[2];
          break;
        }
      }
    }
    mp3dec_init(&dec);
  }

  size_t capacidad = (size_t)largo * 8;  // holgura; se agranda si hace falta
  if (capacidad < 65536) capacidad = 65536;
  float* salida = (float*)malloc(capacidad * sizeof(float));
  if (!salida) { snprintf(error, largoError, "sin memoria"); return NULL; }
  size_t usados = 0;
  long totalMarcos = 0;
  int canalesOut = 0, hzOut = 0;

  int pos = inicio;
  while (pos < largo) {
    mp3dec_frame_info_t info;
    memset(&info, 0, sizeof info);
    short pcm[MINIMP3_MAX_SAMPLES_PER_FRAME];
    int muestras = mp3dec_decode_frame(&dec, datos + pos, largo - pos, pcm, &info);
    if (info.frame_bytes <= 0) break;  // se terminó el audio o hay basura: se corta
    pos += info.frame_bytes;
    if (muestras <= 0) continue;       // marco sin audio (por ejemplo, la info de la etiqueta)
    int ch = info.channels > 0 ? info.channels : 2;
    if (canalesOut == 0) { canalesOut = ch; hzOut = info.hz; }
    size_t necesarios = usados + (size_t)muestras * (size_t)ch;
    if (necesarios > capacidad) {
      while (capacidad < necesarios) capacidad *= 2;
      float* nuevo = (float*)realloc(salida, capacidad * sizeof(float));
      if (!nuevo) { free(salida); snprintf(error, largoError, "sin memoria"); return NULL; }
      salida = nuevo;
    }
    for (int i = 0; i < muestras * ch; i++) salida[usados++] = pcm[i] / 32768.0f;
    totalMarcos += muestras;
  }

  if (totalMarcos == 0 || canalesOut == 0) { free(salida); snprintf(error, largoError, "no se encontró audio MP3"); return NULL; }

  // Recorte del silencio del codificador.
  if (recorteInicio > 0 && recorteInicio + recorteFin < totalMarcos) {
    long quedan = totalMarcos - recorteInicio - recorteFin;
    memmove(salida, salida + (size_t)recorteInicio * (size_t)canalesOut, (size_t)quedan * (size_t)canalesOut * sizeof(float));
    totalMarcos = quedan;
  }

  *canales = canalesOut;
  *hz = hzOut;
  *marcos = totalMarcos;
  return salida;
}

void olp_mp3_liberar(float* datos) { free(datos); }

// ---- Decodificación por pedazos, para el chorro de una emisora de internet ----
// Una emisora no entrega un archivo: entrega el audio a medida que suena. Acá se mantiene un
// decodificador vivo entre pedazo y pedazo, para no perder la continuidad del MP3 (el "bit
// reservoir"): si se empezara de cero en cada marco, se oiría con golpes.

typedef struct {
  mp3dec_t dec;
  int canales, hz;
} olp_mp3_flujo;

void* olp_mp3_flujo_abrir(void) {
  olp_mp3_flujo* f = (olp_mp3_flujo*)calloc(1, sizeof(olp_mp3_flujo));
  if (!f) return NULL;
  mp3dec_init(&f->dec);
  return f;
}

void olp_mp3_flujo_cerrar(void* maneja) { free(maneja); }

// Decodifica todos los marcos completos que entren en 'datos'. Escribe float entrelazado en
// 'salida' (hasta 'maxMuestras' por canal) y devuelve cuántas muestras por canal escribió.
// En 'consumidos' deja cuántos bytes se usaron; en 'canales' y 'hz', lo que diga el primer marco.
int olp_mp3_flujo_decodificar(void* maneja, const unsigned char* datos, int largo, float* salida,
                              int maxMuestras, int* canales, int* hz, int* consumidos) {
  olp_mp3_flujo* f = (olp_mp3_flujo*)maneja;
  *consumidos = 0; *canales = f ? f->canales : 0; *hz = f ? f->hz : 0;
  if (!f || !datos || largo <= 0 || !salida || maxMuestras <= 0) return 0;
  int usados = 0, escritas = 0;
  short pcm[MINIMP3_MAX_SAMPLES_PER_FRAME];
  while (usados < largo) {
    mp3dec_frame_info_t info;
    memset(&info, 0, sizeof info);
    const int muestras = mp3dec_decode_frame(&f->dec, datos + usados, largo - usados, pcm, &info);
    if (info.frame_bytes <= 0) break;              // todavía no hay un marco completo
    usados += info.frame_bytes;
    if (muestras > 0) {
      if (info.channels > 0) f->canales = info.channels;
      if (info.hz > 0) f->hz = info.hz;
      const int ch = info.channels > 0 ? info.channels : 1;
      if (escritas + muestras > maxMuestras) break;
      // Se entrega tal como viene (mono o estéreo); quien llama decide qué hacer con el mono.
      for (int i = 0; i < muestras * ch; i++) salida[escritas * ch + i] = pcm[i] / 32768.0f;
      escritas += muestras;
      f->canales = ch;
    }
  }
  *consumidos = usados;
  *canales = f->canales;
  *hz = f->hz;
  return escritas;
}

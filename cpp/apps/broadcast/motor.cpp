// Motor de aire del Broadcaster en C++ (fase 1). Ver motor.h.
#include "motor.h"

#include <olp/aire.h>
#include <olp/procesador_ruben.h>
#include <olp/aire_ruben.h>
#include <olp/codificador.h>
#include <olp/decodificador.h>
#include <olp/emision.h>
#include <olp/gestor_encoders.h>
#include <olp/lista.h>
#include <olp/salida.h>
#include <olp/planificador.h>
#include <olp/registro.h>
#include <olp/sonda_medios.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <memory>
#include <fstream>

#ifdef _WIN32
#include <windows.h>
#include <mmsystem.h>
#endif

namespace olpb {
namespace {
const int kFrecuencia = 44100;
const int kBloque = 882;  // 20 ms
}

struct Motor::Datos {
  std::mutex candado;
  // Cada pestaña de la ventana (Principal y Auxiliar) tiene su propia lista y su propio reproductor.
  struct Banda {
    olp::ListaDeReproduccion lista;
    std::vector<float> pista;    // muestras de la pista cargada
    size_t pos = 0;
    std::string nombre;
    bool sonando = false;
  };
  Banda bandas[2];
  Banda& banda(int i) { return bandas[i == 1 ? 1 : 0]; }
  Banda pisador;              // suena encima de lo que esté al aire
  std::shared_ptr<olp::RetransmisionAudio> retrans;  // emisora de internet, si hay una conectada
  float volumenPisador = 1.0f;
  float picoMax = 0.0f;       // pico de la señal que sale, desde el último reinicio
  int saturados = 0;

  float volumenReproductor = 1.0f;
  float volumenGeneral = 1.0f;
  bool microfono = false;
  float gananciaMicrofono = 1.0f;
  bool atenuador = true;

  // Locuciones horarias.
  bool locuciones = false, locucionesYMedia = false;
  std::string carpetaLocuciones;
  int volumenLocuciones = 100;
  std::string ultimaLocucion;   // "20261226-09-00": evita repetir la misma dentro del minuto

  // Parrilla de eventos programados.
  olp::Planificador planificador;
  std::vector<olp::EventoParrillaCfg> parrilla;
  int volumenParrilla = 100;
  std::string ultimaParrilla;   // "20261226-09-00-3": qué evento ya sonó

  olp::Salida salida;
  std::mutex candadoSalida;   // la salida se cambia desde la ventana y la usa el bucle de aire
  bool salidaAbierta = false;
  int indiceMicro = -1;       // -1: el que elige Windows
  std::string dispositivo;

  olp::ServidorIntegrado servidorIntegrado;   // emisión sin servidor de afuera
  bool emisionIntegrada = false;
  std::string montajeIntegrado;
  int oyentesIntegrado = 0;

  olp::CodificadorMp3 codificador;      // el del servidor integrado, en esta misma máquina
  olp::GestorEncoders gestor;           // la lista de encoders de afuera: su transporte y su reconexión
  bool emitiendo = false;               // el servidor integrado
  std::string detalleEmision = "sin conectar";

  // Copia del aire para el servidor directo (la llena el bucle y la vacía el publicador).
  std::mutex candadoCopia;
  std::vector<float> copiaAire;
  bool copiandoAire = false;

  olp::CodificadorMp3 grabador;
  std::ofstream archivo;
  bool grabando = false;
  std::string detalleGrabacion;
  std::string avisoSalida;
  int avisosSalida = 0;
  DWORD reintentarSalida = 0;   // hasta cuándo no se vuelve a escribir después de una falla

  Estado publicado;
  std::mutex candadoEstado;
  int marca = 0;

  // Micrófono (Windows): lo capturado se guarda acá y el bucle lo consume.
  std::mutex candadoMicro;
  std::vector<float> colaMicro;
  bool capturando = false;      // el micrófono está abierto y acepta datos
  std::vector<float> bufMicro;      // bloque del micro ya con la ganancia, para pasarlo por los efectos
  olp::AjustesEfectos efectos;      // efectos del canal de micrófono
  int efectosMarca = 0;             // sube cada vez que cambian, para no rearmar la cadena en cada bloque
#ifdef _WIN32
  HWAVEIN hMicro = nullptr;
  WAVEHDR hdrMicro = {};
  std::vector<short> bufferMicro;
  static const int kBloquesMicro = 8;
#endif

  void publicar(const Estado& e) {
    std::lock_guard<std::mutex> g(candadoEstado);
    publicado = e;
    marca++;
    publicado.marca = marca;
  }
};

#ifdef _WIN32
static void CALLBACK alCapturarMicro(HWAVEIN, UINT mensaje, DWORD_PTR instancia, DWORD_PTR, DWORD_PTR) {
  Motor::Datos* d = (Motor::Datos*)instancia;
  if (!d) return;
  if (mensaje != WIM_DATA) return;
  if (!(d->hdrMicro.dwFlags & WHDR_DONE)) return;
  const short* p = (const short*)d->hdrMicro.lpData;
  const int n = (int)(d->hdrMicro.dwBytesRecorded / sizeof(short));
  // Todo el manejo del búfer va con el candado tomado: si el micrófono se está cerrando, no se
  // toca ni se devuelve el búfer (era la forma de caerse al abrir y cerrar el micrófono).
  std::lock_guard<std::mutex> g(d->candadoMicro);
  if (!d->capturando || !d->hMicro) return;
  for (int i = 0; i < n && i < (int)d->bufferMicro.size(); i++)
    d->colaMicro.push_back(p[i] / 32768.0f);
  // Si nadie consume, no crecer sin fin.
  if (d->colaMicro.size() > (size_t)kFrecuencia * 4)
    d->colaMicro.erase(d->colaMicro.begin(),
                       d->colaMicro.begin() + (long)(d->colaMicro.size() - (size_t)kFrecuencia * 2));
  d->hdrMicro.dwFlags &= ~WHDR_DONE;
  waveInAddBuffer(d->hMicro, &d->hdrMicro, sizeof(WAVEHDR));
}
#endif

Motor::Motor() : d_(new Datos()) {}
Motor::~Motor() { terminar(); delete d_; }

bool Motor::iniciar(const std::string& dispositivoSalida, std::string& error) {
  if (corriendo_) return true;
  d_->dispositivo = dispositivoSalida;
  {
    std::lock_guard<std::mutex> gs(d_->candadoSalida);
    if (!d_->salida.abrir(dispositivoSalida, 2, kFrecuencia, error)) return false;
    d_->salidaAbierta = true;
  }
  corriendo_ = true;
  hilo_ = std::thread([this] { bucle(); });
  return true;
}

void Motor::terminar() {
  if (!corriendo_) return;
  corriendo_ = false;
  if (hilo_.joinable()) hilo_.join();
  cerrarMicrofono();
  std::lock_guard<std::mutex> g(d_->candado);
  d_->gestor.detenerTodo();
  if (d_->emitiendo) { d_->codificador.terminar(); d_->emitiendo = false; }
  if (d_->grabando) { d_->grabador.terminar(); if (d_->archivo.is_open()) d_->archivo.close(); d_->grabando = false; }
  {
    std::lock_guard<std::mutex> gs(d_->candadoSalida);
    if (d_->salidaAbierta) { d_->salida.cerrar(); d_->salidaAbierta = false; }
  }
}

void Motor::ponerLista(int banda, const std::vector<std::string>& pistas) {
  std::lock_guard<std::mutex> g(d_->candado);
  Datos::Banda& b = d_->banda(banda);
  b.lista.poner(pistas);
  b.lista.repeticion(olp::Repeticion::Toda);
}

std::vector<std::string> Motor::lista(int banda) const {
  std::lock_guard<std::mutex> g(d_->candado);
  return d_->banda(banda).lista.rutas();
}

bool Motor::cargarSiguiente(int banda) {
  // Se llama con el candado tomado.
  Datos::Banda& b = d_->banda(banda);
  std::string ruta = b.lista.actual();
  if (ruta.empty()) return false;
  std::vector<float> datos;
  std::string error;
  if (!olp::cargarAudio(ruta, datos, error)) {
    b.lista.siguiente(true);
    return false;
  }
  b.pista.swap(datos);
  b.pos = 0;
  size_t barra = ruta.find_last_of("/\\");
  b.nombre = barra == std::string::npos ? ruta : ruta.substr(barra + 1);
  b.sonando = true;
  return true;
}

void Motor::reproducir(int banda, int indice) {
  std::lock_guard<std::mutex> g(d_->candado);
  Datos::Banda& b = d_->banda(banda);
  if (b.lista.vacia()) return;
  if (indice >= 0) b.lista.irA((size_t)indice);
  else if (b.lista.indice() < 0) b.lista.empezar();
  if (!cargarSiguiente(banda)) { b.sonando = false; }
}

void Motor::detenerPista(int banda) {
  std::lock_guard<std::mutex> g(d_->candado);
  Datos::Banda& b = d_->banda(banda);
  b.sonando = false;
  b.pista.clear();
  b.pos = 0;
}

void Motor::siguiente(int banda) {
  std::lock_guard<std::mutex> g(d_->candado);
  Datos::Banda& b = d_->banda(banda);
  if (b.lista.vacia()) return;
  if (!b.lista.siguiente()) { b.sonando = false; return; }
  if (!cargarSiguiente(banda)) b.sonando = false;
}

void Motor::volumenReproductor(int pct) {
  std::lock_guard<std::mutex> g(d_->candado);
  if (pct < 0) pct = 0; if (pct > 100) pct = 100;
  d_->volumenReproductor = (float)pct / 100.0f;
}
void Motor::volumenGeneral(int pct) {
  std::lock_guard<std::mutex> g(d_->candado);
  if (pct < 0) pct = 0; if (pct > 100) pct = 100;
  d_->volumenGeneral = (float)pct / 100.0f;
}
void Motor::gananciaMicrofono(int pct) {
  std::lock_guard<std::mutex> g(d_->candado);
  if (pct < 0) pct = 0; if (pct > 150) pct = 150;
  d_->gananciaMicrofono = (float)pct / 100.0f;
}
void Motor::reiniciarPicos() {
  std::lock_guard<std::mutex> g(d_->candado);
  d_->picoMax = 0.0f;
  d_->saturados = 0;
}

bool Motor::pisar(const std::string& ruta, int volumen, std::string& error) {
  std::vector<float> datos;
  if (!olp::cargarAudio(ruta, datos, error)) return false;
  std::lock_guard<std::mutex> g(d_->candado);
  d_->pisador.pista.swap(datos);
  d_->pisador.pos = 0;
  size_t barra = ruta.find_last_of("/\\");
  d_->pisador.nombre = barra == std::string::npos ? ruta : ruta.substr(barra + 1);
  if (volumen < 0) volumen = 0;
  if (volumen > 150) volumen = 150;
  d_->volumenPisador = (float)volumen / 100.0f;
  d_->pisador.sonando = true;
  return true;
}

void Motor::detenerPisador() {
  std::lock_guard<std::mutex> g(d_->candado);
  d_->pisador.sonando = false;
  d_->pisador.pista.clear();
  d_->pisador.pos = 0;
}

bool Motor::cambiarSalida(const std::string& dispositivo, std::string& error) {
  std::lock_guard<std::mutex> gs(d_->candadoSalida);
  if (d_->salidaAbierta) { d_->salida.cerrar(); d_->salidaAbierta = false; }
  if (!d_->salida.abrir(dispositivo, 2, kFrecuencia, error)) return false;
  d_->salidaAbierta = true;
  d_->dispositivo = dispositivo;
  return true;
}

void Motor::cambiarMicrofono(int indice, std::string& error) {
  bool estaba = false;
  { std::lock_guard<std::mutex> g(d_->candado); estaba = d_->microfono; }
  d_->indiceMicro = indice;
  if (!estaba) return;
  cerrarMicrofono();
  std::string e;
  if (!abrirMicrofono(e)) error = e;
}

void Motor::atenuadorPorVoz(bool activo) {
  std::lock_guard<std::mutex> g(d_->candado);
  d_->atenuador = activo;
}

void Motor::microfono(bool abierto) {
  std::string error;
  if (abierto) {
    if (!abrirMicrofono(error)) {
      std::lock_guard<std::mutex> g(d_->candado);
      d_->detalleEmision = error;
      return;
    }
  } else {
    cerrarMicrofono();
  }
  std::lock_guard<std::mutex> g(d_->candado);
  d_->microfono = abierto;
}

bool Motor::abrirMicrofono(std::string& error) {
#ifdef _WIN32
  if (d_->hMicro) return true;
  WAVEFORMATEX fmt = {};
  fmt.wFormatTag = WAVE_FORMAT_PCM;
  fmt.nChannels = 1;
  fmt.nSamplesPerSec = kFrecuencia;
  fmt.wBitsPerSample = 16;
  fmt.nBlockAlign = 2;
  fmt.nAvgBytesPerSec = kFrecuencia * 2;
  UINT idMicro = d_->indiceMicro < 0 ? (UINT)WAVE_MAPPER : (UINT)d_->indiceMicro;
  MMRESULT r = waveInOpen(&d_->hMicro, idMicro, &fmt, (DWORD_PTR)alCapturarMicro, (DWORD_PTR)d_, CALLBACK_FUNCTION);
  if (r != MMSYSERR_NOERROR) { d_->hMicro = nullptr; error = "no se pudo abrir el micrófono"; return false; }
  d_->bufferMicro.assign((size_t)kFrecuencia / 10, 0);  // 100 ms
  d_->hdrMicro = {};
  d_->hdrMicro.lpData = (LPSTR)d_->bufferMicro.data();
  d_->hdrMicro.dwBufferLength = (DWORD)(d_->bufferMicro.size() * sizeof(short));
  waveInPrepareHeader(d_->hMicro, &d_->hdrMicro, sizeof(WAVEHDR));
  waveInAddBuffer(d_->hMicro, &d_->hdrMicro, sizeof(WAVEHDR));
  waveInStart(d_->hMicro);
  {
    std::lock_guard<std::mutex> g(d_->candadoMicro);
    d_->capturando = true;
  }
  return true;
#else
  error = "el micrófono en Linux todavía no está hecho";
  return false;
#endif
}

void Motor::cerrarMicrofono() {
#ifdef _WIN32
  if (!d_->hMicro) return;
  {
    // Se avisa con el candado tomado: desde acá la devolución de búferes no toca nada.
    std::lock_guard<std::mutex> g(d_->candadoMicro);
    d_->capturando = false;
  }
  waveInStop(d_->hMicro);
  waveInReset(d_->hMicro);            // espera a que vuelvan las devoluciones en curso
  waveInUnprepareHeader(d_->hMicro, &d_->hdrMicro, sizeof(WAVEHDR));
  waveInClose(d_->hMicro);
  d_->hMicro = nullptr;
  std::lock_guard<std::mutex> g(d_->candadoMicro);
  d_->colaMicro.clear();
#endif
}

void Motor::copiarAire(bool activo) {
  std::lock_guard<std::mutex> g(d_->candadoCopia);
  d_->copiandoAire = activo;
  if (!activo) d_->copiaAire.clear();
}

int Motor::sacarAire(float* destino, int fotogramas) {
  std::lock_guard<std::mutex> g(d_->candadoCopia);
  const size_t quiero = (size_t)fotogramas * 2;
  const size_t hay = d_->copiaAire.size() < quiero ? d_->copiaAire.size() : quiero;
  const size_t pares = hay / 2;
  if (pares) std::memcpy(destino, d_->copiaAire.data(), pares * 2 * sizeof(float));
  d_->copiaAire.erase(d_->copiaAire.begin(), d_->copiaAire.begin() + (long)(pares * 2));
  return (int)pares;
}

void Motor::mezclarMicrofono(float* destino, int fotogramas, olp::EfectosCanal* fx) {
  std::lock_guard<std::mutex> g(d_->candadoMicro);
  size_t n = std::min(d_->colaMicro.size(), (size_t)fotogramas);
  if (n == 0) return;
  if (d_->bufMicro.size() < n * 2) d_->bufMicro.resize(n * 2);
  for (size_t i = 0; i < n; i++) {
    float v = d_->colaMicro[i] * d_->gananciaMicrofono;
    d_->bufMicro[i * 2] = v;
    d_->bufMicro[i * 2 + 1] = v;
  }
  d_->colaMicro.erase(d_->colaMicro.begin(), d_->colaMicro.begin() + (long)n);
  // Los efectos van sobre la voz del micrófono, antes de mezclarla con la música.
  if (fx) fx->procesar(d_->bufMicro.data(), n);
  for (size_t i = 0; i < n * 2; i++) destino[i] += d_->bufMicro[i];
}

void Motor::locucionesHorarias(bool activo, bool yMedia, const std::string& carpeta, int volumen) {
  std::lock_guard<std::mutex> g(d_->candado);
  d_->locuciones = activo;
  d_->locucionesYMedia = yMedia;
  d_->carpetaLocuciones = carpeta;
  if (volumen < 0) volumen = 0;
  if (volumen > 150) volumen = 150;
  d_->volumenLocuciones = volumen;
}

void Motor::parrilla(const std::vector<olp::EventoParrillaCfg>& eventos, int volumen) {
  std::vector<olp::EventoProg> prog;
  prog.reserve(eventos.size());
  for (const olp::EventoParrillaCfg& e : eventos) {
    olp::EventoProg p;
    p.nombre = e.nombre;
    p.archivo = e.archivo;
    p.deshabilitado = !e.activo;
    p.prioridad = e.prioridad;
    olp::Regla r;
    r.hora = e.hora;
    r.minuto = e.minuto;
    r.segundo = e.segundo;
    r.dias = e.dias;
    p.reglas.push_back(r);
    prog.push_back(p);
  }
  std::lock_guard<std::mutex> g(d_->candado);
  d_->parrilla = eventos;
  d_->planificador.eventos(prog);
  if (volumen < 0) volumen = 0;
  if (volumen > 150) volumen = 150;
  d_->volumenParrilla = volumen;
}

void Motor::efectosMicrofono(const olp::AjustesEfectos& a) {
  std::lock_guard<std::mutex> g(d_->candadoMicro);
  d_->efectos = a;
  d_->efectosMarca++;
}

void Motor::bucle() {
  olp::CadenaDeAire cadena(kFrecuencia);
  olp::AjustesDeAire ajustes;
  // Manda la cadena de Servicios de Radio (la de Rubén), que es la que él usa en su app: la
  // nuestra sólo suma las fuentes y mide. La compresión, el carácter y la protección de picos los
  // hace su procesador, con sus valores de fábrica.
  ajustes.soloSuma = true;
  cadena.ajustes(ajustes);
  olp::CadenaRuben ciclo;
  int fPrincipal = -1, fAuxiliar = -1, fPisador = -1, fMicro = -1, fRetrans = -1;
  {
    std::string errorCiclo;
    if (ciclo.abrir(kFrecuencia, (size_t)kBloque, errorCiclo)) {
      fPrincipal = ciclo.fuente("deck_1_Principal", olp::CadenaRuben::kPrograma | olp::CadenaRuben::kAtenuable);
      fAuxiliar = ciclo.fuente("deck_3_Auxiliar", olp::CadenaRuben::kPrograma | olp::CadenaRuben::kAtenuable);
      fPisador = ciclo.fuente("pisador", olp::CadenaRuben::kPrograma);
      fMicro = ciclo.fuente("mic_1", olp::CadenaRuben::kSinBanderas);
      fRetrans = ciclo.fuente("retransmision", olp::CadenaRuben::kPrograma | olp::CadenaRuben::kAtenuable);
      olp::anotar("audio: fuentes del ciclo: " + std::to_string(fPrincipal) + ", " +
                  std::to_string(fAuxiliar) + ", " + std::to_string(fPisador) + ", " +
                  std::to_string(fMicro));
    } else {
      olp::anotar("audio: el ciclo de Servicios de Radio no abrió: " + errorCiclo);
    }
  }
  olp::ProcesadorRuben procesador;
  {
    std::string errorProcesador;
    if (!procesador.abrir(kFrecuencia, errorProcesador)) {
      olp::anotar("audio: el procesador de Servicios de Radio no abrió: " + errorProcesador);
      olp::pasoAudio("audio: el procesador de Servicios de Radio no abrió");
    }
  }

  std::vector<float> musica((size_t)kBloque * 2);
  std::vector<float> mezcla((size_t)kBloque * 2);
  // Cada fuente va por separado al ciclo de Rubén: él mezcla, rutea y atenúa por fuente.
  std::vector<float> bloquePrincipal((size_t)kBloque * 2);
  std::vector<float> bloqueAuxiliar((size_t)kBloque * 2);
  std::vector<float> bloquePisador((size_t)kBloque * 2);
  std::vector<float> bloqueRetrans((size_t)kBloque * 2);
  // Efectos del canal de micrófono: una sola cadena, rearmada sólo cuando cambian los ajustes.
  unsigned bloques = 0;
  olp::EfectosCanal efectos;
  efectos.abrir(kFrecuencia);
  int marcaEfectos = -1;
  Estado e;
  auto ultimoAviso = std::chrono::steady_clock::now();

  while (corriendo_) {
    // Locuciones horarias: se revisan antes de armar el bloque, sin tener el candado tomado.
    {
      bool activo = false, yMedia = false;
      std::string carpeta;
      int volumen = 100;
      {
        std::lock_guard<std::mutex> g(d_->candado);
        activo = d_->locuciones;
        yMedia = d_->locucionesYMedia;
        carpeta = d_->carpetaLocuciones;
        volumen = d_->volumenLocuciones;
      }
      static int ultimoSegundoRevisado = -1;
      if (activo && !carpeta.empty()) {
        const olp::Instante ahora = olp::Instante::ahora();
        if (ahora.segundo == ultimoSegundoRevisado) {
          // Ya se revisó este segundo.
        } else {
        ultimoSegundoRevisado = ahora.segundo;
        const bool toca = ahora.minuto == 0 || (yMedia && ahora.minuto == 30);
        if (toca) {
          char marca[32];
          std::snprintf(marca, sizeof(marca), "%d-%02d-%02d", ahora.ymd, ahora.hora, ahora.minuto);
          bool yaSonó;
          {
            std::lock_guard<std::mutex> g(d_->candado);
            yaSonó = d_->ultimaLocucion == marca;
          }
          if (!yaSonó) {
            std::string ruta;
            const std::vector<std::string> nombres =
                olp::nombresDeLocucionHoraria(ahora.hora, ahora.minuto, true);
            const std::vector<std::string> archivos =
                olp::archivosDeCarpeta(carpeta, {".mp3", ".wav", ".ogg", ".flac", ".m4a", ".aac",
                                                 ".wma", ".opus"});
            for (const std::string& n : nombres) {
              for (const std::string& a : archivos) {
                if (a.size() >= n.size() && a.compare(a.size() - n.size(), n.size(), n) == 0) {
                  ruta = carpeta + "/" + a;
                  break;
                }
              }
              if (!ruta.empty()) break;
            }
            if (!ruta.empty()) {
              std::string error;
              if (pisar(ruta, volumen, error)) {
                std::lock_guard<std::mutex> g(d_->candado);
                d_->ultimaLocucion = marca;
              }
            } else {
              // No hay archivo para este minuto: no se reintenta hasta el minuto siguiente.
              std::lock_guard<std::mutex> g(d_->candado);
              d_->ultimaLocucion = marca;
            }
          }
        }
        }
      }
    }
    // Parrilla: qué evento toca en este segundo, si todavía no sonó.
    {
      const olp::Instante ahora = olp::Instante::ahora();
      std::vector<int> tocan;
      std::vector<olp::EventoParrillaCfg> copia;
      int volumen = 100;
      {
        std::lock_guard<std::mutex> g(d_->candado);
        if (!d_->parrilla.empty()) {
          tocan = d_->planificador.vencen({ahora});
          copia = d_->parrilla;
          volumen = d_->volumenParrilla;
        }
      }
      for (int indice : tocan) {
        if (indice < 0 || (size_t)indice >= copia.size()) continue;
        const olp::EventoParrillaCfg& e = copia[(size_t)indice];
        if (e.archivo.empty()) continue;
        char marca[64];
        std::snprintf(marca, sizeof(marca), "%d-%02d-%02d-%02d-%d", ahora.ymd, ahora.hora,
                      ahora.minuto, ahora.segundo, indice);
        bool yaSonó;
        {
          std::lock_guard<std::mutex> g(d_->candado);
          yaSonó = d_->ultimaParrilla == marca;
        }
        if (yaSonó) continue;
        std::string error;
        if (pisar(e.archivo, volumen, error)) {
          std::lock_guard<std::mutex> g(d_->candado);
          d_->ultimaParrilla = marca;
        }
        break;   // uno por vez: si hay varios a la misma hora, el siguiente espera su turno
      }
    }
    olp::pasoAudio("audio: armando el bloque");
    bool sonando, micro, emitir, grabar, pisando;
    float volRep, volGen, ganMicro;
    {
      std::lock_guard<std::mutex> g(d_->candado);
      sonando = d_->banda(0).sonando || d_->banda(1).sonando;
      pisando = d_->pisador.sonando;
      e.pistaPisador = d_->pisador.nombre;
      micro = d_->microfono;
      emitir = d_->emitiendo || d_->gestor.emitiendo();
      grabar = d_->grabando;
      volRep = d_->volumenReproductor;
      volGen = d_->volumenGeneral;
      ganMicro = d_->gananciaMicrofono;
      if (d_->pisador.sonando) {
        Datos::Banda& p = d_->pisador;
        size_t disponible = p.pista.size() > p.pos ? (p.pista.size() - p.pos) / 2 : 0;
        size_t n = std::min((size_t)kBloque, disponible);
        for (size_t i = 0; i < n * 2; i++) {
          bloquePisador[i] += p.pista[p.pos + i] * d_->volumenPisador;
          musica[i] += p.pista[p.pos + i] * d_->volumenPisador;
        }
        p.pos += n * 2;
        if (disponible <= (size_t)kBloque) { p.sonando = false; p.pista.clear(); p.pos = 0; }
      }
      e.pistaPrincipal = d_->banda(0).nombre;
      e.pistaAuxiliar = d_->banda(1).nombre;
      e.sonandoPrincipal = d_->banda(0).sonando;
      e.sonandoAuxiliar = d_->banda(1).sonando;
      e.pista = d_->banda(0).sonando ? d_->banda(0).nombre : d_->banda(1).nombre;
      e.detalleEmision = d_->detalleEmision;
      e.integrada = d_->emitiendo && d_->emisionIntegrada;
      e.detalleGrabacion = d_->detalleGrabacion;
    }
    e.reproduciendo = sonando || pisando;
    e.pisando = pisando;
    e.microfono = micro;
    e.emitiendo = emitir;
    {
      std::lock_guard<std::mutex> g(d_->candado);
      e.avisoSalida = d_->avisoSalida;
      e.avisosSalida = d_->avisosSalida;
    }
    e.grabando = grabar;

    std::fill(musica.begin(), musica.end(), 0.0f);
    std::fill(bloquePrincipal.begin(), bloquePrincipal.end(), 0.0f);
    std::fill(bloqueAuxiliar.begin(), bloqueAuxiliar.end(), 0.0f);
    std::fill(bloquePisador.begin(), bloquePisador.end(), 0.0f);
    if (sonando) {
      std::lock_guard<std::mutex> g(d_->candado);
      for (int b = 0; b < 2; b++) {
        Datos::Banda& bd = d_->banda(b);
        if (!bd.sonando) continue;
        std::vector<float>& destinoBanda = b == 0 ? bloquePrincipal : bloqueAuxiliar;
        size_t disponible = bd.pista.size() > bd.pos ? (bd.pista.size() - bd.pos) / 2 : 0;
        size_t n = std::min((size_t)kBloque, disponible);
        for (size_t i = 0; i < n * 2; i++) {
          destinoBanda[i] += bd.pista[bd.pos + i] * volRep;
          musica[i] += bd.pista[bd.pos + i] * volRep;
        }
        bd.pos += n * 2;
        if (disponible <= (size_t)kBloque) {
          if (!bd.lista.terminoLaPista()) { bd.sonando = false; }
          else if (!cargarSiguiente(b)) bd.sonando = false;
        }
      }
      if (d_->pisador.sonando) {
        Datos::Banda& p = d_->pisador;
        size_t disponible = p.pista.size() > p.pos ? (p.pista.size() - p.pos) / 2 : 0;
        size_t n = std::min((size_t)kBloque, disponible);
        for (size_t i = 0; i < n * 2; i++) {
          bloquePisador[i] += p.pista[p.pos + i] * d_->volumenPisador;
          musica[i] += p.pista[p.pos + i] * d_->volumenPisador;
        }
        p.pos += n * 2;
        if (disponible <= (size_t)kBloque) { p.sonando = false; p.pista.clear(); p.pos = 0; }
      }
      e.pistaPrincipal = d_->banda(0).nombre;
      e.pistaAuxiliar = d_->banda(1).nombre;
      e.sonandoPrincipal = d_->banda(0).sonando;
      e.sonandoAuxiliar = d_->banda(1).sonando;
      e.pista = d_->banda(0).sonando ? d_->banda(0).nombre : d_->banda(1).nombre;
    }

    std::fill(mezcla.begin(), mezcla.end(), 0.0f);
    olp::pasoAudio("audio: mezclando las pistas");
    if (micro) {
      olp::pasoAudio("audio: mezclando el micrófono");
      {
        std::lock_guard<std::mutex> gm(d_->candadoMicro);
        if (d_->efectosMarca != marcaEfectos) {
          efectos.ajustes(d_->efectos);
          marcaEfectos = d_->efectosMarca;
        }
      }
      mezclarMicrofono(mezcla.data(), kBloque, &efectos);
    } else if (marcaEfectos != -1) {
      // Con el micrófono cerrado la cola de los efectos no tiene que quedar sonando.
      efectos.reiniciar();
      efectos.abrir(kFrecuencia);
      marcaEfectos = -1;
    }

    std::vector<float> salidaAire((size_t)kBloque * 2);
    olp::pasoAudio("audio: cadena de aire de Servicios de Radio (ciclo y bus)");
    // La mezcla, el ruteo y la atenuación por voz los hace el ciclo de él.
    if (ciclo.activa()) {
      ciclo.empujar(fPrincipal, bloquePrincipal.data());
      ciclo.empujar(fAuxiliar, bloqueAuxiliar.data());
      ciclo.empujar(fPisador, bloquePisador.data());
      // La retransmisión entra como una fuente más; si no hay nada conectado va en silencio.
      {
        std::shared_ptr<olp::RetransmisionAudio> rt;
        { std::lock_guard<std::mutex> g(d_->candado); rt = d_->retrans; }
        if (rt && rt->andando()) {
          std::fill(bloqueRetrans.begin(), bloqueRetrans.end(), 0.0f);
          rt->sacar(bloqueRetrans.data(), kBloque);
          ciclo.empujar(fRetrans, bloqueRetrans.data());
        }
      }
      if (micro) ciclo.empujar(fMicro, mezcla.data());
      ciclo.correr(micro, d_->atenuador, 1.0f, salidaAire.data());
    } else {
      // Sin ciclo no hay sonido: se avisa una sola vez y se manda silencio, nunca un ruido raro.
      std::fill(salidaAire.begin(), salidaAire.end(), 0.0f);
    }
    // Su procesador, sobre la mezcla ya sumada: cuatro bandas, recorte suave, sin limitador final.
    olp::pasoAudio("audio: procesador de Servicios de Radio");
    procesador.procesar(salidaAire.data(), (size_t)kBloque);
    olp::pasoAudio("audio: cadena de aire lista");
    for (size_t i = 0; i < salidaAire.size(); i++) salidaAire[i] *= volGen;

    {
      std::lock_guard<std::mutex> g(d_->candado);
      for (float v : salidaAire) {
        float a = v < 0 ? -v : v;
        if (a > d_->picoMax) d_->picoMax = a;
        if (a >= 1.0f) d_->saturados++;
      }
    }
    bool sinSalida = false;
    {
      std::lock_guard<std::mutex> gs(d_->candadoSalida);
      olp::pasoAudio("audio: escribiendo en la salida");
      if (d_->salidaAbierta && GetTickCount() >= d_->reintentarSalida) {
        if (!d_->salida.escribir(salidaAire.data(), kBloque)) {
          // La salida dejó de responder: se anota, se avisa una sola vez y se espera un rato antes
          // de volver a intentar, en vez de quedarse girando para siempre.
          const std::string motivo = d_->salida.motivoDeFalla();
          {
            std::lock_guard<std::mutex> g(d_->candado);
            d_->avisoSalida = motivo.empty() ? "la salida de sonido dejó de responder" : motivo;
            d_->avisosSalida++;
          }
          d_->reintentarSalida = GetTickCount() + 5000;
        }
      }
      sinSalida = !d_->salidaAbierta;
    }

    olp::pasoAudio("audio: enviando a la salida y al codificador");
    if (emitir) {
      std::lock_guard<std::mutex> g(d_->candado);
      if (d_->emitiendo) d_->codificador.escribir(salidaAire.data(), kBloque);
      d_->gestor.escribirAire(salidaAire.data(), kBloque);
    }
    if (grabar) {
      std::lock_guard<std::mutex> g(d_->candado);
      if (d_->grabando) d_->grabador.escribir(salidaAire.data(), kBloque);
    }
    {
      std::lock_guard<std::mutex> g(d_->candadoCopia);
      if (d_->copiandoAire) {
        // Cuatro segundos de reserva: si el publicador se atrasa, se tira lo más viejo.
        const size_t tope = (size_t)kFrecuencia * 2 * 4;
        if (d_->copiaAire.size() + salidaAire.size() > tope)
          d_->copiaAire.erase(d_->copiaAire.begin(),
                              d_->copiaAire.begin() + (long)(d_->copiaAire.size() + salidaAire.size() - tope));
        d_->copiaAire.insert(d_->copiaAire.end(), salidaAire.begin(), salidaAire.end());
      }
    }

    {
      std::lock_guard<std::mutex> g(d_->candado);
      e.saturados = d_->saturados;
      e.picoDb = d_->picoMax > 0.0f ? 20.0 * std::log10((double)d_->picoMax) : -120.0;
    }
    // Cada segundo queda anotado el número de bloque: si se cae siempre en el mismo, se sabe.
    if (++bloques == 50) {
      bloques = 0;
      olp::anotar("audio: 50 bloques más, todo en orden");
    }
    olp::pasoAudio("audio: publicando el estado");
    d_->publicar(e);
    // El paso lo marca la salida; si no hay salida, se duerme el bloque.
    if (sinSalida) std::this_thread::sleep_for(std::chrono::milliseconds(20));
  }
}

bool Motor::emitirLista(const std::vector<olp::EncoderCfg>& lista, bool todos, std::string& error) {
  // La conexión se hace fuera del candado: puede tardar y el aire no se puede frenar.
  d_->gestor.frecuencia(kFrecuencia);
  d_->gestor.configurar(lista);
  const int cuantos = todos ? d_->gestor.arrancarTodos() : d_->gestor.arrancar();
  std::string motivo;
  int conAuto = 0;
  for (const auto& c : lista) if (c.tipo != "Servidor integrado" && c.autoConectar) ++conAuto;
  if (!cuantos) {
    for (const auto& i : d_->gestor.estado()) {
      if (!i.detalle.empty()) { motivo = i.nombre + ": " + i.detalle; break; }
    }
    if (motivo.empty()) motivo = conAuto ? "no se pudo conectar ningún encoder"
                                        : "no hay ningún encoder con la autoconexión prendida";
    std::lock_guard<std::mutex> g(d_->candado);
    d_->detalleEmision = motivo;
    error = motivo;
    return false;
  }
  std::lock_guard<std::mutex> g(d_->candado);
  d_->detalleEmision = cuantos == 1 ? "emitiendo a 1 servidor"
                                    : "emitiendo a " + std::to_string(cuantos) + " servidores";
  return true;
}

std::vector<olp::InfoEncoder> Motor::estadoEncoders() { return d_->gestor.estado(); }

bool Motor::conectarEncoder(const std::string& id, std::string& error) {
  const bool ok = d_->gestor.conectar(id, error);
  std::lock_guard<std::mutex> g(d_->candado);
  if (ok) d_->detalleEmision = "emitiendo";
  else d_->detalleEmision = error;
  return ok;
}

void Motor::desconectarEncoder(const std::string& id) {
  d_->gestor.desconectar(id);
}

void Motor::cortarEmision() {
  d_->gestor.detenerTodo();   // fuera del candado: cerrar puede tardar
  std::lock_guard<std::mutex> g(d_->candado);
  if (d_->emitiendo) { d_->codificador.terminar(); d_->emitiendo = false; }
  if (d_->emisionIntegrada) {
    d_->servidorIntegrado.detener();
    d_->emisionIntegrada = false;
    d_->oyentesIntegrado = 0;
  }
  d_->detalleEmision = "desconectado";
}

bool Motor::emitirIntegrado(const std::string& montaje, const std::string& nombre,
                            const std::string& genero, int kbps, int puerto, int maxOyentes,
                            bool exigirClave, const std::string& usuarios, std::string& error) {
  std::lock_guard<std::mutex> g(d_->candado);
  if (d_->emitiendo) return true;
  const std::string punto = montaje.empty() ? "/stream" : montaje;
  if (!d_->servidorIntegrado.abrir("0.0.0.0", (unsigned)(puerto > 0 ? puerto : 8000))) {
    error = "no se pudo preparar el servidor integrado";
    d_->detalleEmision = error;
    return false;
  }
  olp::MontajeIntegrado m;
  m.puntoDeMontaje = punto;
  m.nombre = nombre.empty() ? "Ol Producciones" : nombre;
  m.genero = genero;
  m.kbps = kbps;
  m.maxOyentes = maxOyentes;
  m.exigirClave = exigirClave;
  m.usuarios = usuarios;
  if (!d_->servidorIntegrado.registrar(m)) {
    error = "no se pudo abrir el punto de montaje " + punto;
    d_->detalleEmision = error;
    return false;
  }
  if (!d_->servidorIntegrado.arrancar()) {
    error = "no se pudo abrir el puerto " + std::to_string(puerto);
    d_->detalleEmision = error;
    return false;
  }
  std::string err;
  if (!d_->codificador.abrir(kFrecuencia, kbps, false, err)) {
    d_->servidorIntegrado.detener();
    error = err;
    d_->detalleEmision = err;
    return false;
  }
  d_->montajeIntegrado = punto;
  d_->emisionIntegrada = true;
  d_->codificador.alSalir([this](const unsigned char* datos, int cuantos) {
    if (d_->emisionIntegrada) d_->servidorIntegrado.publicar(d_->montajeIntegrado, datos, (size_t)cuantos);
  });
  d_->emitiendo = true;
  d_->detalleEmision = "emitiendo desde esta máquina en el puerto " + std::to_string(puerto);
  return true;
}

int Motor::oyentesIntegrado() {
  std::lock_guard<std::mutex> g(d_->candado);
  if (!d_->emitiendo || !d_->emisionIntegrada) return -1;
  d_->oyentesIntegrado = d_->servidorIntegrado.oyentes(d_->montajeIntegrado);
  return d_->oyentesIntegrado;
}

bool Motor::grabar(const std::string& ruta, int kbps, std::string& error) {
  std::lock_guard<std::mutex> g(d_->candado);
  if (d_->grabando) return true;
  d_->archivo.open(ruta, std::ios::binary | std::ios::trunc);
  if (!d_->archivo) { error = "no se pudo crear el archivo"; return false; }
  std::string err;
  if (!d_->grabador.abrir(kFrecuencia, kbps, false, err)) { error = err; d_->archivo.close(); return false; }
  d_->grabador.alSalir([this](const unsigned char* datos, int cuantos) {
    d_->archivo.write((const char*)datos, cuantos);
  });
  d_->grabando = true;
  d_->detalleGrabacion = ruta;
  return true;
}

void Motor::detenerGrabacion() {
  std::lock_guard<std::mutex> g(d_->candado);
  if (!d_->grabando) return;
  d_->grabando = false;
  d_->grabador.terminar();
  if (d_->archivo.is_open()) d_->archivo.close();
  d_->detalleGrabacion = "grabación terminada";
}

bool Motor::conectarRetransmision(const std::string& url, std::string& error)
{
  std::lock_guard<std::mutex> g(d_->candado);
  if (!d_->retrans) d_->retrans = std::make_shared<olp::RetransmisionAudio>();
  if (!d_->retrans->abrir(url, 8000, error)) return false;
  olp::anotar("retransmisión: conectando con " + url);
  return true;
}

void Motor::desconectarRetransmision()
{
  std::shared_ptr<olp::RetransmisionAudio> fuera;
  {
    std::lock_guard<std::mutex> g(d_->candado);
    fuera.swap(d_->retrans);
  }
  if (fuera) { fuera->cerrar(); olp::anotar("retransmisión: desconectada"); }
}

std::string Motor::estadoRetransmision()
{
  std::lock_guard<std::mutex> g(d_->candado);
  return d_->retrans ? d_->retrans->estado() : "cortada";
}

std::string Motor::tituloRetransmision()
{
  std::lock_guard<std::mutex> g(d_->candado);
  return d_->retrans ? d_->retrans->titulo() : std::string();
}

Estado Motor::estado() {
  std::lock_guard<std::mutex> g(d_->candadoEstado);
  return d_->publicado;
}

}  // namespace olpb

// Ol Producciones Broadcaster, núcleo de aire sin ventanas (Linux y Windows).
// Corre solo: listas, planificador y mezcla. Sin interfaz: se opera por archivos y por código.
// Esta primera versión: reproduce WAV de 44100 Hz, mezcla a estéreo, dispara los eventos del
// planificador y escribe el estado en la salida estándar. La salida de audio a dispositivo y los
// codificadores se agregan en la capa de plataforma.
#include <olp/config.h>
#include <olp/json.h>
#include <olp/audio_engine.h>
#include <olp/salida.h>
#include <olp/decodificador.h>
#include <olp/codificador.h>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <string>
#include <thread>
#include <vector>

namespace {

const int kFrecuencia = 44100;
const int kBloque = 882;  // 20 ms

struct Pista {
  std::vector<float> datos;  // estéreo entrelazado
  size_t pos = 0;
  bool cargada() const { return !datos.empty(); }
  bool fin() const { return pos >= datos.size(); }
};

// Carga cualquier formato que entienda el motor (WAV, MP3, OGG) ya convertido a estéreo 44100.
bool leerWav(const std::string& ruta, Pista& p, std::string& error) {
  std::vector<float> datos;
  if (!olp::cargarAudio(ruta, datos, error)) return false;
  p.datos = std::move(datos);
  p.pos = 0;
  return true;
}

struct Regla {
  std::string hora, tipo, archivo;
  std::vector<std::string> archivos;
  int dias = 127;
  bool habilitada = true;
  bool disparadaHoy = false;
};

std::vector<Regla> leerParrilla(const std::string& ruta, std::string& aviso) {
  std::vector<Regla> r;
  std::ifstream f(ruta);
  if (!f) { aviso = "no hay parrilla en " + ruta; return r; }
  std::string texto((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
  bool ok = false; olp::Json j = olp::Json::parse(texto, &ok);
  if (!ok) { aviso = "la parrilla no es JSON válido"; return r; }
  const olp::Json& lista = j.at("Reglas").type == olp::Json::Array ? j.at("Reglas") : j.at("Eventos");
  for (const auto& e : lista.a) {
    Regla g;
    g.hora = e.at("Hora").str(); g.tipo = e.at("Tipo").str(); g.archivo = e.at("Archivo").str();
    g.dias = e.at("Dias").num(127);
    g.habilitada = e.at("Habilitada").type == olp::Json::Bool ? e.at("Habilitada").boolean(true) : true;
    for (const auto& a : e.at("Archivos").a) g.archivos.push_back(a.str());
    if (!g.hora.empty() && g.habilitada) r.push_back(g);
  }
  return r;
}

std::string dos(int n) { char b[8]; std::snprintf(b, sizeof b, "%02d", n); return b; }
void horaLocal(std::tm& m) {
  std::time_t t = std::time(nullptr);
#ifdef _WIN32
  localtime_s(&m, &t);
#else
  localtime_r(&t, &m);
#endif
}
std::string ahoraHoraMinuto() { std::tm m; horaLocal(m); return dos(m.tm_hour) + ":" + dos(m.tm_min); }
std::string ahoraTexto() { std::tm m; horaLocal(m); return dos(m.tm_hour) + ":" + dos(m.tm_min) + ":" + dos(m.tm_sec); }
int diaDeHoy() { std::tm m; horaLocal(m); return ((m.tm_wday + 6) % 7); }  // 0 = lunes

// Estado en un archivo JSON, para poder operar el aire por código desde afuera.
void escribirEstado(const std::string& ruta, const std::string& pista, double pos, double dur,
                    float pico, size_t eventos, const std::string& proximo, long bloques, double aire,
                    const std::string& salida, long cuadrosSalida) {
  olp::Json j; j.type = olp::Json::Object;
  auto str = [](const std::string& v) { olp::Json x; x.type = olp::Json::String; x.s = v; return x; };
  auto num = [](double v) { olp::Json x; x.type = olp::Json::Number; x.n = v; return x; };
  j.o["hora"] = str(ahoraTexto());
  j.o["pista"] = str(pista);
  j.o["posicion_seg"] = num(pos);
  j.o["duracion_seg"] = num(dur);
  j.o["pico_dbfs"] = num(pico);
  j.o["eventos"] = num((double)eventos);
  j.o["proximo_evento"] = str(proximo);
  j.o["bloques"] = num((double)bloques);
  j.o["aire_seg"] = num(aire);
  j.o["salida"] = str(salida);
  j.o["salida_cuadros"] = num((double)cuadrosSalida);
  std::string tmp = ruta + ".nuevo";
  { std::ofstream f(tmp, std::ios::binary); if (!f) return; f << j.dump(); }
  std::rename(tmp.c_str(), ruta.c_str());
}

}  // namespace

int main(int argc, char** argv) {
  std::string rutaAjustes, rutaParrilla;
  double velocidad = 1.0; int segundos = 0; bool hablarAvisos = true; std::string rutaEstado;
  std::string dispositivoSalida = "default";
  std::string rutaProbar;
  std::string rutaVolcar;
  std::string rutaGrabacion;
  int kbpsGrabacion = 320;
  bool sinSalida = false;
  for (int i = 1; i < argc; i++) {
    std::string a = argv[i];
    if (a == "--ajustes" && i + 1 < argc) rutaAjustes = argv[++i];
    else if (a == "--parrilla" && i + 1 < argc) rutaParrilla = argv[++i];
    else if (a == "--velocidad" && i + 1 < argc) velocidad = std::atof(argv[++i]);
    else if (a == "--segundos" && i + 1 < argc) segundos = std::atoi(argv[++i]);
    else if (a == "--sin-avisos") hablarAvisos = false;
    else if (a == "--estado" && i + 1 < argc) rutaEstado = argv[++i];
    else if (a == "--salida" && i + 1 < argc) dispositivoSalida = argv[++i];
    else if (a == "--sin-salida") sinSalida = true;
    else if (a == "--probar-archivo" && i + 1 < argc) rutaProbar = argv[++i];
    else if (a == "--volcar" && i + 1 < argc) rutaVolcar = argv[++i];
    else if (a == "--grabar-mp3" && i + 1 < argc) rutaGrabacion = argv[++i];
    else if (a == "--kbps" && i + 1 < argc) kbpsGrabacion = std::atoi(argv[++i]);
    else if (a == "--ayuda") {
      std::printf("olp_nucleo [--ajustes ruta] [--parrilla ruta] [--estado ruta] [--salida dispositivo] [--sin-salida]\n"
                  "           [--grabar-mp3 ruta] [--kbps N] [--velocidad N] [--segundos N] [--sin-avisos]\n"
                  "           [--probar-archivo ruta] [--volcar ruta.raw]\n");
      return 0;
    }
  }
  if (!rutaProbar.empty()) {
    // Prueba de lectura: informa qué se leyó de un archivo, sin abrir el aire.
    std::vector<float> datos;
    std::string error, clase;
    int hz = 0, canales = 0;
    if (!olp::cargarAudio(rutaProbar, datos, error, &clase, &hz, &canales)) {
      std::printf("no se pudo leer %s: %s\n", rutaProbar.c_str(), error.c_str());
      return 1;
    }
    double segundos = (double)(datos.size() / 2) / (double)olp::kFrecuenciaAire;
    std::printf("archivo: %s\nformato: %s\noriginal: %d Hz, %d canales\nmuestras estéreo 44100: %zu (%.3f segundos)\npico: %.2f dBFS\n",
                rutaProbar.c_str(), clase.c_str(), hz, canales, datos.size() / 2, segundos,
                olp::picoDbfs(datos.data(), (int)datos.size()));
    if (!rutaVolcar.empty()) {
      // Copia cruda de lo decodificado, para comparar contra el original en las pruebas.
      std::ofstream f(rutaVolcar, std::ios::binary);
      if (!f) { std::printf("no se pudo escribir %s\n", rutaVolcar.c_str()); return 1; }
      for (float v : datos) {
        float x = v > 1.0f ? 1.0f : (v < -1.0f ? -1.0f : v);
        short s16 = (short)(x >= 0 ? x * 32767.0f + 0.5f : x * 32767.0f - 0.5f);
        f.write((const char*)&s16, 2);
      }
      std::printf("copia cruda: %s\n", rutaVolcar.c_str());
    }
    return 0;
  }
  olp::Config cfg = olp::Config::load();
  if (!rutaAjustes.empty()) {
    std::ifstream f(rutaAjustes);
    if (f) { std::string t((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>()); bool ok = false; auto j = olp::Json::parse(t, &ok); if (ok) cfg = olp::Config::fromJson(j); }
  }
  if (rutaParrilla.empty()) rutaParrilla = cfg.dir().empty() ? "programacion.json" : olp::Config::dir() + "/programacion.json";

  std::string aviso;
  std::vector<Regla> reglas = leerParrilla(rutaParrilla, aviso);
  std::printf("%s núcleo de aire iniciado. Lista principal: %d pistas. Planificador: %d eventos. %s\n",
              ahoraTexto().c_str(), (int)cfg.mainList.size(), (int)reglas.size(), aviso.c_str());
  if (hablarAvisos) { }

  olp::Salida salida;
  if (!sinSalida) {
    std::string errSalida;
    if (salida.abrir(dispositivoSalida, 2, kFrecuencia, errSalida)) {
      std::printf("%s  salida de sonido: %s\n", ahoraTexto().c_str(), salida.dispositivo().c_str());
    } else {
      std::printf("%s  sin salida de sonido (%s). El aire sigue corriendo igual.\n", ahoraTexto().c_str(), errSalida.c_str());
    }
  }

  olp::CodificadorMp3 grabador;
  std::ofstream archivoGrabacion;
  if (!rutaGrabacion.empty()) {
    archivoGrabacion.open(rutaGrabacion, std::ios::binary | std::ios::trunc);
    std::string errGrab;
    if (!archivoGrabacion) {
      std::printf("%s  no se pudo crear el archivo de grabación %s\n", ahoraTexto().c_str(), rutaGrabacion.c_str());
    } else if (!grabador.abrir(kFrecuencia, kbpsGrabacion, false, errGrab)) {
      std::printf("%s  sin grabación (%s)\n", ahoraTexto().c_str(), errGrab.c_str());
    } else {
      grabador.alSalir([&archivoGrabacion](const unsigned char* d, int n) { archivoGrabacion.write((const char*)d, n); });
      std::printf("%s  grabando en MP3: %s (%d kbps)\n", ahoraTexto().c_str(), rutaGrabacion.c_str(), kbpsGrabacion);
    }
  }

  Pista principal, evento;
  std::string pistaActual;
  size_t indiceLista = 0;
  float volumen = cfg.masterVol / 100.0f;
  std::vector<float> mezcla((size_t)kBloque * 2);
  auto ultimoEstado = std::chrono::steady_clock::now();
  std::string ultimoMinuto;
  auto arranque = std::chrono::steady_clock::now();
  double acumulado = 0;
  long bloques = 0;

  while (true) {
    if (segundos > 0 && acumulado >= segundos) break;
    // Cargar la siguiente pista de la lista principal cuando la anterior terminó.
    if (!principal.cargada() || principal.fin()) {
      principal = Pista();
      if (!cfg.mainList.empty()) {
        for (size_t intento = 0; intento < cfg.mainList.size(); intento++) {
          std::string ruta = cfg.mainList[indiceLista % cfg.mainList.size()];
          indiceLista++;
          std::string err;
          if (leerWav(ruta, principal, err)) { pistaActual = ruta; std::printf("%s  sonando: %s\n", ahoraTexto().c_str(), ruta.c_str()); break; }
          std::printf("%s  no se pudo usar %s (%s)\n", ahoraTexto().c_str(), ruta.c_str(), err.c_str());
        }
      }
    }
    // Mezclar el bloque.
    std::fill(mezcla.begin(), mezcla.end(), 0.0f);
    if (principal.cargada() && !principal.fin()) {
      size_t quedan = principal.datos.size() - principal.pos;
      size_t n = quedan < mezcla.size() ? quedan : mezcla.size();
      for (size_t i = 0; i < n; i++) mezcla[i] += principal.datos[principal.pos + i];
      principal.pos += n;
    }
    if (evento.cargada() && !evento.fin()) {
      size_t quedan = evento.datos.size() - evento.pos;
      size_t n = quedan < mezcla.size() ? quedan : mezcla.size();
      for (size_t i = 0; i < n; i++) mezcla[i] += evento.datos[evento.pos + i];
      evento.pos += n;
    }
    for (auto& v : mezcla) { v *= volumen; if (v > 1.0f) v = 1.0f; else if (v < -1.0f) v = -1.0f; }
    bloques++;
    float pico = olp::picoDbfs(mezcla.data(), (int)mezcla.size());
    if (salida.activa()) salida.escribir(mezcla.data(), kBloque);
    if (grabador.abierto()) grabador.escribir(mezcla.data(), kBloque);

    // Planificador: una revisión por minuto, con los días de la semana.
    std::string minuto = ahoraHoraMinuto();
    if (minuto != ultimoMinuto) {
      ultimoMinuto = minuto;
      int hoy = diaDeHoy();
      for (auto& r : reglas) {
        if (r.hora != minuto) continue;
        if (r.dias != 0 && (r.dias & (1 << hoy)) == 0) continue;
        std::string archivo = !r.archivos.empty() ? r.archivos.front() : r.archivo;
        if (archivo.empty()) { std::printf("%s  evento %s (%s) sin archivo\n", ahoraTexto().c_str(), r.hora.c_str(), r.tipo.c_str()); continue; }
        std::string err;
        if (leerWav(archivo, evento, err)) std::printf("%s  evento disparado: %s %s -> %s\n", ahoraTexto().c_str(), r.hora.c_str(), r.tipo.c_str(), archivo.c_str());
        else std::printf("%s  evento %s no se pudo cargar (%s): %s\n", ahoraTexto().c_str(), r.hora.c_str(), err.c_str(), archivo.c_str());
      }
    }

    // Estado en archivo cada segundo, para operar por código.
    if (!rutaEstado.empty() && bloques % 50 == 0) {
      std::string pista = pistaActual;
      double pos = principal.datos.empty() ? 0 : (double)principal.pos / 2.0 / kFrecuencia;
      double dur = principal.datos.empty() ? 0 : (double)principal.datos.size() / 2.0 / kFrecuencia;
      std::string prox;
      for (const auto& r : reglas) if (r.hora >= ahoraHoraMinuto() && (prox.empty() || r.hora < prox)) prox = r.hora;
      escribirEstado(rutaEstado, pista, pos, dur, pico, reglas.size(), prox, bloques, acumulado,
                     salida.activa() ? salida.dispositivo() : std::string(), salida.cuadrosEscritos());
    }
    // Estado cada 10 segundos.
    auto ahora = std::chrono::steady_clock::now();
    if (std::chrono::duration_cast<std::chrono::seconds>(ahora - ultimoEstado).count() >= 10) {
      ultimoEstado = ahora;
      std::printf("%s  estado: %ld bloques, pico %.1f dBFS, volumen %d %%, pista %zu de %d\n",
                  ahoraTexto().c_str(), bloques, pico, (int)(volumen * 100), (indiceLista == 0 ? 0 : indiceLista - 1) + 1, (int)cfg.mainList.size());
    }

    acumulado += 0.020;
    auto siguiente = arranque + std::chrono::microseconds((long long)(acumulado * 1e6 / (velocidad <= 0 ? 1.0 : velocidad)));
    std::this_thread::sleep_until(siguiente);
  }
  if (grabador.abierto()) {
    grabador.terminar();
    grabador.cerrar();
    archivoGrabacion.close();
    std::printf("%s  grabación terminada: %ld bytes\n", ahoraTexto().c_str(), grabador.bytesCodificados());
  }
  std::printf("%s  fin: %ld bloques procesados, %.1f segundos de aire\n", ahoraTexto().c_str(), bloques, acumulado);
  return 0;
}

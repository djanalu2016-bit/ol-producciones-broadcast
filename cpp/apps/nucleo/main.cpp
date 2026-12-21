// Ol Producciones Broadcaster, núcleo de aire sin ventanas (Linux y Windows).
// Corre solo: listas, planificador y mezcla. Sin interfaz: se opera por archivos y por código.
// Esta primera versión: reproduce WAV de 44100 Hz, mezcla a estéreo, dispara los eventos del
// planificador y escribe el estado en la salida estándar. La salida de audio a dispositivo y los
// codificadores se agregan en la capa de plataforma.
#include <olp/config.h>
#include <olp/json.h>
#include <olp/audio_engine.h>
#include <olp/salida.h>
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

// WAV PCM 16 bits. Acepta 44100 Hz estéreo o mono (el mono se duplica). Otra cosa se rechaza con motivo.
bool leerWav(const std::string& ruta, Pista& p, std::string& error) {
  std::ifstream f(ruta, std::ios::binary);
  if (!f) { error = "no se pudo abrir"; return false; }
  char cab[44]; f.read(cab, 44);
  if (f.gcount() < 44 || std::memcmp(cab, "RIFF", 4) != 0 || std::memcmp(cab + 8, "WAVE", 4) != 0) { error = "no es WAV"; return false; }
  auto u16 = [&](int o) { return (int)(unsigned char)cab[o] | ((int)(unsigned char)cab[o + 1] << 8); };
  auto u32 = [&](int o) { return (unsigned)u16(o) | ((unsigned)u16(o + 2) << 16); };
  int canales = u16(22), bits = u16(34);
  unsigned hz = u32(24);
  if (bits != 16) { error = "solo PCM de 16 bits"; return false; }
  if ((int)hz != kFrecuencia) { error = "solo 44100 Hz"; return false; }
  if (canales != 1 && canales != 2) { error = "solo mono o estéreo"; return false; }
  unsigned datosBytes = u32(40);
  std::vector<char> crudo(datosBytes);
  f.read(crudo.data(), datosBytes);
  size_t leidos = (size_t)f.gcount();
  int marcos = (int)(leidos / (2 * canales));
  p.datos.resize((size_t)marcos * 2);
  const short* s = (const short*)crudo.data();
  for (int i = 0; i < marcos; i++) {
    float l = s[i * canales] / 32768.0f;
    float r = canales == 2 ? s[i * canales + 1] / 32768.0f : l;
    p.datos[i * 2] = l; p.datos[i * 2 + 1] = r;
  }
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
    else if (a == "--ayuda") {
      std::printf("olp_nucleo [--ajustes ruta] [--parrilla ruta] [--estado ruta] [--salida dispositivo] [--sin-salida] [--velocidad N] [--segundos N] [--sin-avisos]\n");
      return 0;
    }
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
  std::printf("%s  fin: %ld bloques procesados, %.1f segundos de aire\n", ahoraTexto().c_str(), bloques, acumulado);
  return 0;
}

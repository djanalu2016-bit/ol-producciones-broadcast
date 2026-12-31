// La lista de encoders: cada uno con su MP3 (nuestro LAME) y su sesión de Servicios de Radio.
// El bucle de reconexión es el de él: revisa toda la lista cada 10 segundos y vuelve a conectar los
// que se cayeron, salvo los que se desconectaron a mano.
#include <olp/gestor_encoders.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <thread>

#include <olp/codificador.h>
#include <olp/emisor_ruben.h>
#include <olp/registro.h>

namespace olp {

namespace {
bool esShoutcast(const EncoderCfg& c) {
  return c.estilo == "Shoutcast" || c.estilo == "Shoutcast 1";
}
}  // namespace

std::string InfoEncoder::estadoTexto() const {
  switch (estado) {
    case EstadoEncoder::Emitiendo: return "Emitiendo";
    case EstadoEncoder::Conectando: return "Conectando";
    case EstadoEncoder::Error: return detalle.empty() ? "Con error" : "Con error: " + detalle;
    default: return "Desconectado";
  }
}

struct GestorEncoders::Envio {
  EmisorRuben emisor;        // se destruye último: el codificador lo usa al terminar
  CodificadorMp3 codificador;
  std::mutex candadoCod;     // serializa escribir y terminar
  std::atomic<bool> activo{false};
};

struct GestorEncoders::Activo {
  EncoderCfg cfg;
  std::shared_ptr<Envio> envio;
  bool manualDesconectado = false;
  EstadoEncoder estado = EstadoEncoder::Desconectado;
  std::string detalle;
};

GestorEncoders::GestorEncoders() = default;

GestorEncoders::~GestorEncoders() { detenerTodo(); }

void GestorEncoders::configurar(const std::vector<EncoderCfg>& lista) {
  std::lock_guard<std::mutex> g(candado_);
  std::vector<std::unique_ptr<Activo>> nuevos;
  for (const auto& c : lista) {
    if (c.tipo == "Servidor integrado") continue;   // ese lo maneja el motor, acá no
    auto a = std::make_unique<Activo>();
    a->cfg = c;
    for (auto& viejo : activos_) {
      if (viejo && viejo->cfg.id == c.id) {
        a->envio = viejo->envio;
        a->manualDesconectado = viejo->manualDesconectado;
        a->estado = viejo->estado;
        a->detalle = viejo->detalle;
        viejo->envio.reset();
        break;
      }
    }
    nuevos.push_back(std::move(a));
  }
  // Lo que ya no está en la lista se apaga, fuera del candado: cerrar puede tardar y el aire no
  // se puede quedar esperando.
  std::vector<std::shared_ptr<Envio>> aCerrar;
  for (auto& viejo : activos_) {
    if (viejo && viejo->envio) { aCerrar.push_back(viejo->envio); viejo->envio.reset(); }
  }
  activos_ = std::move(nuevos);
  for (auto& e : aCerrar) cerrarEnvio(e);
}

std::shared_ptr<GestorEncoders::Envio> GestorEncoders::abrirEnvio(const EncoderCfg& cfg,
                                                                 std::string& error) {
  auto envio = std::make_shared<Envio>();
  const bool mono = cfg.canales == "Mono";
  if (!envio->codificador.abrir(frecuencia_, cfg.kbps > 0 ? cfg.kbps : 128, mono, error)) return nullptr;
  auto* crudo = envio.get();
  envio->codificador.alSalir([crudo](const unsigned char* datos, int cuantos) {
    crudo->emisor.enviar(datos, (std::size_t)cuantos);
  });

  EmisorRubenCfg e;
  e.shoutcast = esShoutcast(cfg);
  e.servidor = cfg.host;
  e.puerto = cfg.puerto > 0 ? cfg.puerto : 8000;
  e.usuario = cfg.usuario.empty() ? "source" : cfg.usuario;
  e.clave = cfg.clave();
  e.montaje = cfg.monte.empty() ? "/live" : cfg.monte;
  e.nombre = cfg.nombre;
  e.kbps = cfg.kbps > 0 ? cfg.kbps : 128;
  e.frecuencia = frecuencia_;
  e.canales = mono ? 1 : 2;
  if (!envio->emisor.abrir(e, error)) {
    envio->codificador.terminar();
    return nullptr;
  }
  envio->activo = true;
  return envio;
}

void GestorEncoders::cerrarEnvio(const std::shared_ptr<Envio>& envio) {
  if (!envio) return;
  envio->activo = false;
  {
    std::lock_guard<std::mutex> g(envio->candadoCod);
    envio->codificador.terminar();
  }
  envio->emisor.cerrar();
}

bool GestorEncoders::conectar(const std::string& id, std::string& error) {
  std::shared_ptr<Envio> nuevo;
  EncoderCfg cfg;
  {
    std::lock_guard<std::mutex> g(candado_);
    Activo* a = buscar(id);
    if (!a) { error = "ese encoder no está en la lista"; return false; }
    if (a->envio && a->envio->emisor.conectado()) return true;
    a->manualDesconectado = false;
    a->estado = EstadoEncoder::Conectando;
    a->detalle.clear();
    cfg = a->cfg;
  }
  // La conexión se hace sin candado: puede tardar y el aire no se puede frenar.
  nuevo = abrirEnvio(cfg, error);
  std::shared_ptr<Envio> viejo;
  bool ok = false;
  {
    std::lock_guard<std::mutex> g(candado_);
    Activo* a = buscar(id);
    if (!a) {
      ok = false;
    } else if (!nuevo) {
      a->estado = EstadoEncoder::Error;
      a->detalle = error;
      ok = false;
    } else {
      viejo = a->envio;
      a->envio = nuevo;
      a->estado = EstadoEncoder::Emitiendo;
      a->detalle.clear();
      ok = true;
    }
  }
  if (!ok) { if (nuevo) cerrarEnvio(nuevo); return false; }
  if (viejo) cerrarEnvio(viejo);
  return true;
}

void GestorEncoders::desconectar(const std::string& id) {
  std::shared_ptr<Envio> envio;
  {
    std::lock_guard<std::mutex> g(candado_);
    Activo* a = buscar(id);
    if (!a) return;
    a->manualDesconectado = true;
    a->estado = EstadoEncoder::Desconectado;
    a->detalle.clear();
    envio = a->envio;
    a->envio.reset();
  }
  cerrarEnvio(envio);
}

int GestorEncoders::arrancar() { return arrancarLista(false); }

int GestorEncoders::arrancarTodos() { return arrancarLista(true); }

int GestorEncoders::arrancarLista(bool todos) {
  std::vector<std::string> ids;
  {
    std::lock_guard<std::mutex> g(candado_);
    for (auto& a : activos_) if (a && (todos || a->cfg.autoConectar)) ids.push_back(a->cfg.id);
  }
  // Todos a la vez: con varios servidores, esperar uno atrás del otro dejaría la ventana trabada
  // tantos segundos como servidores haya.
  std::atomic<int> andando{0};
  std::vector<std::thread> hilos;
  for (const auto& id : ids) {
    hilos.emplace_back([this, id, &andando] {
      std::string error;
      if (conectar(id, error)) andando.fetch_add(1);
      else anotar("encoder " + id + ": " + error);
    });
  }
  for (auto& h : hilos) if (h.joinable()) h.join();
  {
    std::lock_guard<std::mutex> g(candado_);
    if (!corriendo_) { corriendo_ = true; hilo_ = std::thread([this] { vigilar(); }); }
  }
  return andando.load();
}

void GestorEncoders::detenerTodo() {
  {
    std::lock_guard<std::mutex> g(candado_);
    corriendo_ = false;
  }
  if (hilo_.joinable()) hilo_.join();
  std::vector<std::shared_ptr<Envio>> envios;
  {
    std::lock_guard<std::mutex> g(candado_);
    for (auto& a : activos_) {
      if (!a) continue;
      a->manualDesconectado = true;
      a->estado = EstadoEncoder::Desconectado;
      if (a->envio) { envios.push_back(a->envio); a->envio.reset(); }
    }
  }
  for (auto& e : envios) cerrarEnvio(e);
}

bool GestorEncoders::emitiendo() const {
  std::lock_guard<std::mutex> g(candado_);
  for (const auto& a : activos_) if (a && a->envio) return true;
  return false;
}

void GestorEncoders::escribirAire(const float* muestras, int cuadros) {
  if (!muestras || cuadros <= 0) return;
  std::vector<std::shared_ptr<Envio>> copia;
  {
    std::lock_guard<std::mutex> g(candado_);
    if (activos_.empty()) return;
    for (const auto& a : activos_) if (a && a->envio) copia.push_back(a->envio);
  }
  for (auto& e : copia) {
    if (!e->activo.load()) continue;
    std::lock_guard<std::mutex> g(e->candadoCod);
    e->codificador.escribir(muestras, cuadros);
  }
}

void GestorEncoders::actualizarMetadata(const std::string& titulo) {
  std::vector<std::shared_ptr<Envio>> copia;
  {
    std::lock_guard<std::mutex> g(candado_);
    for (const auto& a : activos_) if (a && a->envio && a->cfg.meta) copia.push_back(a->envio);
  }
  for (auto& e : copia) e->emisor.actualizarMetadata(titulo);
}

std::vector<InfoEncoder> GestorEncoders::estado() const {
  std::vector<InfoEncoder> salida;
  std::lock_guard<std::mutex> g(candado_);
  for (const auto& a : activos_) {
    if (!a) continue;
    InfoEncoder i;
    i.id = a->cfg.id;
    i.nombre = a->cfg.nombre;
    i.servidor = a->cfg.host + (a->cfg.puerto ? ":" + std::to_string(a->cfg.puerto) : "");
    i.autoConectar = a->cfg.autoConectar;
    i.manualDesconectado = a->manualDesconectado;
    i.estado = a->estado;
    i.detalle = a->detalle;
    if (a->envio) {
      i.bytes = a->envio->emisor.bytesEnviados();
      if (i.estado == EstadoEncoder::Emitiendo && !a->envio->emisor.conectado()) {
        i.estado = EstadoEncoder::Desconectado;
        i.detalle = "se cortó la conexión";
      }
    }
    salida.push_back(i);
  }
  return salida;
}

GestorEncoders::Activo* GestorEncoders::buscar(const std::string& id) {
  for (auto& a : activos_) if (a && a->cfg.id == id) return a.get();
  return nullptr;
}

// El bucle de reconexión de él: cada 10 segundos recorre toda la lista y vuelve a conectar lo que
// se cayó, si tiene autoconexión y no lo desconectaron a mano.
void GestorEncoders::vigilar() {
  while (corriendo_) {
    for (int i = 0; i < kReintentoMs / 100 && corriendo_; ++i)
      std::this_thread::sleep_for(std::chrono::milliseconds(100));
    if (!corriendo_) break;
    std::vector<std::string> ids;
    std::vector<std::shared_ptr<Envio>> aCerrar;
    {
      std::lock_guard<std::mutex> g(candado_);
      for (auto& a : activos_) {
        if (!a || !a->cfg.autoConectar || a->manualDesconectado) continue;
        const bool vivo = a->envio && a->envio->emisor.conectado();
        if (!vivo) {
          if (a->envio) { aCerrar.push_back(a->envio); a->envio.reset(); }
          a->estado = EstadoEncoder::Conectando;
          ids.push_back(a->cfg.id);
        }
      }
    }
    for (auto& e : aCerrar) cerrarEnvio(e);
    for (const auto& id : ids) {
      std::string error;
      if (!conectar(id, error)) anotar("encoder " + id + ": " + error);
    }
  }
}

}  // namespace olp

#include <olp/servidor_integrado.h>

namespace olp {
namespace {
extern "C" {
void* srb_iserver_create(const char* host, unsigned port);
int srb_iserver_register_mount(void* h, const char* mount, const char* codec, const char* name,
                               const char* genre, int bitrate, int max_listeners, int auth_enabled,
                               const char* users_tab_newline);
int srb_iserver_unregister_mount(void* h, const char* mount);
int srb_iserver_start(void* h);
unsigned srb_iserver_port(void* h);
int srb_iserver_running(void* h);
void srb_iserver_stop(void* h);
void srb_iserver_destroy(void* h);
int srb_iserver_set_title(void* h, const char* mount, const char* title);
int srb_iserver_broadcast(void* h, const char* mount, const char* data, std::size_t size);
int srb_iserver_listener_count(void* h, const char* mount);
int srb_iserver_status(void* h, char* out, std::size_t capacity);
}
}  // namespace

ServidorIntegrado::ServidorIntegrado() = default;

ServidorIntegrado::~ServidorIntegrado() {
  if (servidor_) srb_iserver_destroy(servidor_);
}

bool ServidorIntegrado::abrir(const std::string& direccion, unsigned puerto) {
  if (servidor_) {
    srb_iserver_destroy(servidor_);
    servidor_ = nullptr;
  }
  servidor_ = srb_iserver_create(direccion.c_str(), puerto);
  return servidor_ != nullptr;
}

bool ServidorIntegrado::registrar(const MontajeIntegrado& m) {
  if (!servidor_) return false;
  return srb_iserver_register_mount(servidor_, m.puntoDeMontaje.c_str(), m.codec.c_str(),
                                    m.nombre.c_str(), m.genero.c_str(), m.kbps, m.maxOyentes,
                                    m.exigirClave ? 1 : 0, m.usuarios.c_str()) != 0;
}

bool ServidorIntegrado::quitar(const std::string& puntoDeMontaje) {
  if (!servidor_) return false;
  return srb_iserver_unregister_mount(servidor_, puntoDeMontaje.c_str()) != 0;
}

bool ServidorIntegrado::arrancar() { return servidor_ && srb_iserver_start(servidor_) != 0; }
void ServidorIntegrado::detener() {
  if (servidor_) srb_iserver_stop(servidor_);
}
unsigned ServidorIntegrado::puerto() const { return servidor_ ? srb_iserver_port(servidor_) : 0; }
bool ServidorIntegrado::andando() const { return servidor_ && srb_iserver_running(servidor_) != 0; }

bool ServidorIntegrado::publicar(const std::string& puntoDeMontaje, const unsigned char* datos,
                                 size_t cuantos) {
  if (!servidor_ || !datos || cuantos == 0) return false;
  return srb_iserver_broadcast(servidor_, puntoDeMontaje.c_str(), (const char*)datos, cuantos) != 0;
}

int ServidorIntegrado::oyentes(const std::string& puntoDeMontaje) const {
  return servidor_ ? srb_iserver_listener_count(servidor_, puntoDeMontaje.c_str()) : -1;
}

bool ServidorIntegrado::titulo(const std::string& puntoDeMontaje, const std::string& texto) {
  if (!servidor_) return false;
  return srb_iserver_set_title(servidor_, puntoDeMontaje.c_str(), texto.c_str()) != 0;
}

std::string ServidorIntegrado::estadoJson() const {
  if (!servidor_) return std::string();
  std::string buffer(8192, '\0');
  int largo = srb_iserver_status(servidor_, &buffer[0], buffer.size());
  if (largo <= 0) return std::string();
  buffer.resize((size_t)largo);
  return buffer;
}

}  // namespace olp

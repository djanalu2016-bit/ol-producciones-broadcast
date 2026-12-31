#include <olp/servidor_directo.h>

#include <olp/json.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstring>
#include <deque>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#ifndef SECURITY_WIN32
#define SECURITY_WIN32
#endif
#include <security.h>
#include <schannel.h>
#include <wincrypt.h>
#include <ncrypt.h>
#else
#include <arpa/inet.h>
#include <cerrno>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <unistd.h>
#endif

namespace olp {
namespace {

#ifdef _WIN32
using Socket = SOCKET;
const Socket SOCKET_MALO = INVALID_SOCKET;
void cerrarSocket(Socket s) {
  if (s != SOCKET_MALO) {
    shutdown(s, SD_BOTH);
    closesocket(s);
  }
}
void iniciarRedes() {
  static bool hecho = false;
  if (!hecho) {
    WSADATA d;
    WSAStartup(MAKEWORD(2, 2), &d);
    hecho = true;
  }
}
#else
using Socket = int;
const Socket SOCKET_MALO = -1;
void cerrarSocket(Socket s) {
  if (s != SOCKET_MALO) {
    shutdown(s, SHUT_RDWR);
    ::close(s);
  }
}
void iniciarRedes() {}
#endif

// ---------- reloj de la cadena ----------
const unsigned char MARCA_RELOJ[12] = {'S', 'R', 'B', 0, 'C', 'L', 'O', 'C', 'K', 13, 10, 1};
constexpr int LARGO_RELOJ = 12 + 12;
constexpr long long US = 1000000;

long long ahoraUtcMicrosegundos() {
  using namespace std::chrono;
  return (long long)duration_cast<microseconds>(system_clock::now().time_since_epoch()).count();
}

// Diferencia entre la hora local y la UTC, en segundos. Va en el paquete de reloj para que el
// receptor pueda mostrar la hora de la estación.
int diferenciaCivil(long long segundos) {
  std::time_t t = (std::time_t)segundos;
  std::tm local{};
#ifdef _WIN32
  if (localtime_s(&local, &t) != 0) return 0;
  const long long comoUtc = _mkgmtime64(&local);
#else
  if (localtime_r(&t, &local) == nullptr) return 0;
  const long long comoUtc = (long long)timegm(&local);
#endif
  return (int)(comoUtc - (long long)t);
}

void escribirNumero(unsigned char* p, unsigned long long valor, int bytes) {
  for (int i = bytes; i > 0; valor >>= 8) p[--i] = (unsigned char)(valor & 255);
}

// ---------- transporte: socket pelado o TLS ----------
struct Transporte {
  Socket s = SOCKET_MALO;
  virtual ~Transporte() { cerrarSocket(s); }
  virtual bool leerExacto(void* destino, size_t cuantos) = 0;
  virtual bool escribirTodo(const void* origen, size_t cuantos) = 0;
  bool escribirPaquete(const void* datos, size_t cuantos) {
    if (cuantos == 0 || cuantos > (size_t)MAX_PAQUETE_DIRECTO) return false;
    unsigned char cabecera[2] = {(unsigned char)((cuantos >> 8) & 0xFF), (unsigned char)(cuantos & 0xFF)};
    return escribirTodo(cabecera, 2) && escribirTodo(datos, cuantos);
  }
};

struct TransporteSimple : Transporte {
  bool leerExacto(void* destino, size_t cuantos) override {
    char* p = (char*)destino;
    while (cuantos > 0) {
      int n = (int)recv(s, p, (int)cuantos, 0);
      if (n <= 0) return false;
      p += n;
      cuantos -= (size_t)n;
    }
    return true;
  }
  bool escribirTodo(const void* origen, size_t cuantos) override {
    const char* p = (const char*)origen;
    while (cuantos > 0) {
#ifdef _WIN32
      int n = send(s, p, (int)cuantos, 0);
#else
      int n = (int)send(s, p, cuantos, MSG_NOSIGNAL);
#endif
      if (n <= 0) return false;
      p += n;
      cuantos -= (size_t)n;
    }
    return true;
  }
};

#ifdef _WIN32
// ---------- TLS con SChannel, que viene con Windows ----------
bool bloquePem(const std::string& ruta, const char* etiqueta, std::vector<unsigned char>& salida) {
  FILE* f = fopen(ruta.c_str(), "rb");
  if (!f) return false;
  std::string texto;
  char buf[4096];
  size_t n;
  while ((n = fread(buf, 1, sizeof buf, f)) > 0) texto.append(buf, n);
  fclose(f);
  std::string ini = std::string("-----BEGIN ") + etiqueta + "-----";
  std::string fin = std::string("-----END ") + etiqueta + "-----";
  size_t a = texto.find(ini);
  if (a == std::string::npos) return false;
  a += ini.size();
  size_t b = texto.find(fin, a);
  if (b == std::string::npos) return false;
  std::string cuerpo;
  for (size_t i = a; i < b; ++i) {
    char c = texto[i];
    if (c == '\r' || c == '\n' || c == ' ' || c == '\t') continue;
    cuerpo.push_back(c);
  }
  auto valor = [](char c) -> int {
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= 'a' && c <= 'z') return c - 'a' + 26;
    if (c >= '0' && c <= '9') return c - '0' + 52;
    if (c == '+') return 62;
    if (c == '/') return 63;
    return -1;
  };
  int acumulado = 0, bits = 0;
  for (char c : cuerpo) {
    int v = valor(c);
    if (v < 0) continue;
    acumulado = (acumulado << 6) | v;
    bits += 6;
    if (bits >= 8) {
      bits -= 8;
      salida.push_back((unsigned char)((acumulado >> bits) & 0xFF));
    }
  }
  return !salida.empty();
}

// Certificado y clave privada desde dos archivos PEM, para SChannel.
bool cargarCertificado(const std::string& certRuta, const std::string& claveRuta,
                       std::vector<unsigned char>& certDer, std::vector<unsigned char>& claveDer) {
  return bloquePem(certRuta, "CERTIFICATE", certDer) && bloquePem(claveRuta, "PRIVATE KEY", claveDer);
}

struct TransporteTls : Transporte {
  CredHandle* cred = nullptr;
  CtxtHandle ctx = {};
  bool hayCtx = false;
  SecPkgContext_StreamSizes medidas = {};
  std::vector<char> cifrado, plano;
  size_t posPlano = 0;

  bool leerCifrado() {
    char buf[16384];
    int n = recv(s, buf, sizeof buf, 0);
    if (n <= 0) return false;
    cifrado.insert(cifrado.end(), buf, buf + n);
    return true;
  }
  bool enviarTodo(const char* datos, size_t cuantos) {
    while (cuantos > 0) {
      int n = send(s, datos, (int)cuantos, 0);
      if (n <= 0) return false;
      datos += n;
      cuantos -= (size_t)n;
    }
    return true;
  }
  bool saludo() {
    const DWORD banderas = ASC_REQ_STREAM | ASC_REQ_SEQUENCE_DETECT | ASC_REQ_REPLAY_DETECT |
                           ASC_REQ_CONFIDENTIALITY | ASC_REQ_ALLOCATE_MEMORY;
    if (cifrado.empty() && !leerCifrado()) return false;
    for (;;) {
      SecBuffer entrada[2] = {{(ULONG)cifrado.size(), SECBUFFER_TOKEN, cifrado.data()},
                              {0, SECBUFFER_EMPTY, nullptr}};
      SecBufferDesc descEntrada = {SECBUFFER_VERSION, 2, entrada};
      SecBuffer salida = {0, SECBUFFER_TOKEN, nullptr};
      SecBufferDesc descSalida = {SECBUFFER_VERSION, 1, &salida};
      DWORD atributos = 0;
      TimeStamp vence;
      SECURITY_STATUS st = AcceptSecurityContext(cred, hayCtx ? &ctx : nullptr, &descEntrada, banderas,
                                                SECURITY_NATIVE_DREP, hayCtx ? nullptr : &ctx,
                                                &descSalida, &atributos, &vence);
      if (st == SEC_E_OK || st == SEC_I_CONTINUE_NEEDED) hayCtx = true;
      if (entrada[1].BufferType == SECBUFFER_EXTRA) {
        cifrado.erase(cifrado.begin(), cifrado.end() - (long)entrada[1].cbBuffer);
      } else if (st != SEC_E_INCOMPLETE_MESSAGE) {
        cifrado.clear();
      }
      if (salida.pvBuffer) {
        bool bien = true;
        if (salida.cbBuffer) bien = enviarTodo((const char*)salida.pvBuffer, salida.cbBuffer);
        FreeContextBuffer(salida.pvBuffer);
        if (!bien) return false;
      }
      if (st == SEC_E_OK)
        return QueryContextAttributes(&ctx, SECPKG_ATTR_STREAM_SIZES, &medidas) == 0;
      if (st == SEC_I_CONTINUE_NEEDED || st == SEC_E_INCOMPLETE_MESSAGE) {
        if (!leerCifrado()) return false;
        continue;
      }
      return false;
    }
  }
  bool descifrar() {
    for (;;) {
      SecBuffer trozos[4] = {{(ULONG)cifrado.size(), SECBUFFER_DATA, cifrado.data()},
                             {0, SECBUFFER_EMPTY, nullptr},
                             {0, SECBUFFER_EMPTY, nullptr},
                             {0, SECBUFFER_EMPTY, nullptr}};
      SecBufferDesc desc = {SECBUFFER_VERSION, 4, trozos};
      SECURITY_STATUS st = DecryptMessage(&ctx, &desc, 0, nullptr);
      if (st == SEC_E_INCOMPLETE_MESSAGE) {
        if (!leerCifrado()) return false;
        continue;
      }
      if (st != SEC_E_OK) return false;
      plano.clear();
      posPlano = 0;
      size_t sobra = 0;
      for (const SecBuffer& b : trozos) {
        if (b.BufferType == SECBUFFER_DATA) {
          const char* p = (const char*)b.pvBuffer;
          plano.insert(plano.end(), p, p + b.cbBuffer);
        } else if (b.BufferType == SECBUFFER_EXTRA) {
          sobra += b.cbBuffer;
        }
      }
      if (sobra) cifrado.erase(cifrado.begin(), cifrado.end() - (long)sobra);
      else cifrado.clear();
      return true;
    }
  }
  bool leerExacto(void* destino, size_t cuantos) override {
    char* p = (char*)destino;
    while (cuantos > 0) {
      if (posPlano >= plano.size()) {
        if (!descifrar()) return false;
        if (plano.empty()) continue;
      }
      size_t hay = plano.size() - posPlano;
      size_t tomo = hay < cuantos ? hay : cuantos;
      memcpy(p, plano.data() + posPlano, tomo);
      posPlano += tomo;
      p += tomo;
      cuantos -= tomo;
    }
    return true;
  }
  bool escribirTodo(const void* origen, size_t cuantos) override {
    const char* p = (const char*)origen;
    while (cuantos > 0) {
      size_t trozo = cuantos > medidas.cbMaximumMessage ? medidas.cbMaximumMessage : cuantos;
      std::vector<char> buf(medidas.cbHeader + trozo + medidas.cbTrailer);
      memcpy(buf.data() + medidas.cbHeader, p, trozo);
      SecBuffer trozos[4] = {{medidas.cbHeader, SECBUFFER_STREAM_HEADER, buf.data()},
                             {(ULONG)trozo, SECBUFFER_DATA, buf.data() + medidas.cbHeader},
                             {medidas.cbTrailer, SECBUFFER_STREAM_TRAILER,
                              buf.data() + medidas.cbHeader + trozo},
                             {0, SECBUFFER_EMPTY, nullptr}};
      SecBufferDesc desc = {SECBUFFER_VERSION, 4, trozos};
      if (EncryptMessage(&ctx, 0, &desc, 0) != 0) return false;
      size_t total = trozos[0].cbBuffer + trozos[1].cbBuffer + trozos[2].cbBuffer;
      if (!enviarTodo(buf.data(), total)) return false;
      p += trozo;
      cuantos -= trozo;
    }
    return true;
  }
  ~TransporteTls() override {
    if (hayCtx) DeleteSecurityContext(&ctx);
  }
};
#endif  // _WIN32

long long ahoraMs() {
  using namespace std::chrono;
  return (long long)duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
}

}  // namespace

std::vector<unsigned char> paqueteDeReloj() {
  std::vector<unsigned char> p(LARGO_RELOJ, 0);
  memcpy(p.data(), MARCA_RELOJ, sizeof MARCA_RELOJ);
  const long long utc = ahoraUtcMicrosegundos();
  escribirNumero(p.data() + 12, (unsigned long long)utc, 8);
  escribirNumero(p.data() + 20,
                 (unsigned long long)(diferenciaCivil(utc / US) + 86400), 4);
  return p;
}

bool esPaqueteDeReloj(const void* datos, size_t cuantos, long long* utcMicrosegundos) {
  if (!datos || cuantos < sizeof MARCA_RELOJ) return false;
  if (memcmp(datos, MARCA_RELOJ, sizeof MARCA_RELOJ) != 0) return false;
  if (cuantos != (size_t)LARGO_RELOJ) return true;   // es reloj, aunque no se pueda leer la hora
  if (utcMicrosegundos) {
    const unsigned char* p = (const unsigned char*)datos + 12;
    unsigned long long v = 0;
    for (int i = 0; i < 8; ++i) v = (v << 8) | p[i];
    *utcMicrosegundos = (long long)v;
  }
  return true;
}

// ---------- servidor ----------
class ServidorDirecto::Privado {
 public:
  ServidorDirectoCfg cfg;
  Autorizar autorizar;
  Aviso aviso;
  Socket escucha = SOCKET_MALO;
  std::thread hiloAcepta;
  std::atomic<bool> corriendo{false};
  std::atomic<bool> parando{false};
  mutable std::mutex candado;

  struct Cliente {
    std::shared_ptr<Transporte> transporte;
    std::thread hilo;
    std::mutex candado;
    std::condition_variable aviso;
    std::deque<std::vector<unsigned char>> pendientes;
    std::atomic<bool> cerrado{false};
    std::string nombre;
    std::atomic<int> kbps{0};
    bool reloj = false;
  };
  std::vector<std::shared_ptr<Cliente>> clientes;

#ifdef _WIN32
  CredHandle credencial = {};
  bool hayCredencial = false;
  PCCERT_CONTEXT certificado = nullptr;
#endif

  void decir(const std::string& t) {
    Aviso a = aviso;
    if (a) a(t);
  }

  bool prepararTls(std::string& error) {
    if (cfg.certRuta.empty() || cfg.claveRuta.empty()) return true;   // sin TLS
#ifdef _WIN32
    std::vector<unsigned char> certDer, claveDer;
    if (!cargarCertificado(cfg.certRuta, cfg.claveRuta, certDer, claveDer)) {
      error = "no se pudo leer el certificado o la clave del servidor directo";
      return false;
    }
    certificado = CertCreateCertificateContext(X509_ASN_ENCODING, certDer.data(), (DWORD)certDer.size());
    if (!certificado) {
      error = "el certificado del servidor directo no es válido";
      return false;
    }
    NCRYPT_PROV_HANDLE prov = 0;
    NCRYPT_KEY_HANDLE clave = 0;
    SECURITY_STATUS st = NCryptOpenStorageProvider(&prov, MS_KEY_STORAGE_PROVIDER, 0);
    if (st == SEC_E_OK)
      st = NCryptImportKey(prov, 0, NCRYPT_PKCS8_PRIVATE_KEY_BLOB, nullptr, &clave, claveDer.data(),
                           (DWORD)claveDer.size(), 0);
    SecureZeroMemory(claveDer.data(), claveDer.size());
    if (st != SEC_E_OK) {
      if (prov) NCryptFreeObject(prov);
      error = "la clave del servidor directo no se pudo cargar";
      return false;
    }
    CERT_KEY_CONTEXT kc = {};
    kc.cbSize = sizeof kc;
    kc.hNCryptKey = clave;
    kc.dwKeySpec = CERT_NCRYPT_KEY_SPEC;
    if (!CertSetCertificateContextProperty(certificado, CERT_KEY_CONTEXT_PROP_ID, 0, &kc)) {
      NCryptFreeObject(clave);
      NCryptFreeObject(prov);
      error = "Windows no aceptó la clave del servidor directo";
      return false;
    }
    SCHANNEL_CRED sc = {};
    sc.dwVersion = SCHANNEL_CRED_VERSION;
    sc.cCreds = 1;
    sc.paCred = &certificado;
    sc.grbitEnabledProtocols = SP_PROT_TLS1_2_SERVER | SP_PROT_TLS1_3_SERVER;
    sc.dwFlags = SCH_CRED_NO_SYSTEM_MAPPER;
    if (AcquireCredentialsHandleA(nullptr, UNISP_NAME_A, SECPKG_CRED_INBOUND, nullptr, &sc, nullptr,
                                  nullptr, &credencial, nullptr) != SEC_E_OK) {
      error = "Windows no pudo preparar el TLS del servidor directo";
      return false;
    }
    hayCredencial = true;
    return true;
#else
    error = "el servidor directo con TLS funciona en Windows; acá va sin TLS";
    return false;
#endif
  }

  std::shared_ptr<Transporte> nuevoTransporte(Socket s, std::string& error) {
    if (cfg.certRuta.empty()) {
      auto t = std::make_shared<TransporteSimple>();
      t->s = s;
      return t;
    }
#ifdef _WIN32
    auto t = std::make_shared<TransporteTls>();
    t->s = s;
    t->cred = &credencial;
    if (!t->saludo()) {
      error = "el receptor no completó el TLS";
      return nullptr;
    }
    return t;
#else
    (void)s;
    error = "sin TLS en este sistema";
    return nullptr;
#endif
  }

  void atender(std::shared_ptr<Cliente> c) {
    std::string error;
    // El saludo ya se hizo al aceptar; acá se lee el pedido de identificación.
    unsigned char cabecera[2];
    if (!c->transporte->leerExacto(cabecera, 2)) return;
    size_t largo = ((size_t)cabecera[0] << 8) | cabecera[1];
    if (largo == 0 || largo > (size_t)MAX_PAQUETE_DIRECTO) return;
    std::string texto(largo, '\0');
    if (!c->transporte->leerExacto(&texto[0], largo)) return;
    bool ok = false;
    Json pedido = Json::parse(texto, &ok);
    if (!ok || pedido.type != Json::Object) return;
    const std::string usuario = pedido.at("user").str();
    const std::string clave = pedido.at("password").str();
    const int kbps = pedido.at("bitrate").num(0);
    const bool quiereReloj = pedido.at("srb_clock_v1").boolean(false);
    if (usuario.empty() || kbps <= 0 || kbps > 512 || !autorizar || !autorizar(usuario, clave, kbps)) {
      c->transporte->escribirPaquete("ERR", 3);
      decir("servidor directo: rechazado " + (usuario.empty() ? std::string("sin nombre") : usuario));
      return;
    }
    {
      std::lock_guard<std::mutex> g(c->candado);
      c->nombre = usuario;
      c->reloj = quiereReloj;
      c->kbps.store(kbps);
    }
    if (!c->transporte->escribirPaquete("OK", 2)) return;
    decir("servidor directo: entró " + usuario + " a " + std::to_string(kbps) + " kbps" +
          (quiereReloj ? " con reloj" : ""));
    long long ultimoReloj = 0;
    for (;;) {
      std::vector<unsigned char> paquete;
      {
        std::unique_lock<std::mutex> g(c->candado);
        c->aviso.wait_for(g, std::chrono::seconds(1), [&] { return c->cerrado.load() || !c->pendientes.empty(); });
        if (c->cerrado.load()) break;
        if (!c->pendientes.empty()) {
          paquete.swap(c->pendientes.front());
          c->pendientes.pop_front();
        }
      }
      const long long ahora = ahoraMs();
      if (c->reloj && ahora - ultimoReloj >= 5000) {
        std::vector<unsigned char> reloj = paqueteDeReloj();
        if (!c->transporte->escribirPaquete(reloj.data(), reloj.size())) break;
        ultimoReloj = ahora;
      }
      if (!paquete.empty() && !c->transporte->escribirPaquete(paquete.data(), paquete.size())) break;
    }
    decir("servidor directo: salió " + c->nombre);
  }

  void aceptar() {
    while (!parando.load()) {
      fd_set leer;
      FD_ZERO(&leer);
      FD_SET(escucha, &leer);
      timeval espera{0, 200000};
      int listos = select((int)escucha + 1, &leer, nullptr, nullptr, &espera);
      if (listos <= 0) continue;
      Socket nuevo = accept(escucha, nullptr, nullptr);
      if (nuevo == SOCKET_MALO) continue;
      int uno = 1;
      setsockopt(nuevo, IPPROTO_TCP, TCP_NODELAY, (const char*)&uno, sizeof uno);
      std::string error;
      auto transporte = nuevoTransporte(nuevo, error);
      if (!transporte) {
        cerrarSocket(nuevo);
        if (!error.empty()) decir("servidor directo: " + error);
        continue;
      }
      auto c = std::make_shared<Cliente>();
      c->transporte = transporte;
      {
        std::lock_guard<std::mutex> g(candado);
        clientes.push_back(c);
      }
      c->hilo = std::thread([this, c] {
        atender(c);
        c->cerrado.store(true);
        c->aviso.notify_all();
        {
          std::lock_guard<std::mutex> g(candado);
          clientes.erase(std::remove(clientes.begin(), clientes.end(), c), clientes.end());
        }
      });
      c->hilo.detach();
    }
    corriendo.store(false);
  }

  ~Privado() { detener(); }

  void detener() {
    if (parando.exchange(true)) return;
    cerrarSocket(escucha);
    escucha = SOCKET_MALO;
    if (hiloAcepta.joinable()) hiloAcepta.join();
    std::vector<std::shared_ptr<Cliente>> copia;
    {
      std::lock_guard<std::mutex> g(candado);
      copia = clientes;
    }
    for (auto& c : copia) {
      c->cerrado.store(true);
      c->aviso.notify_all();
      if (c->transporte) cerrarSocket(c->transporte->s);
    }
#ifdef _WIN32
    if (hayCredencial) {
      FreeCredentialsHandle(&credencial);
      hayCredencial = false;
    }
    if (certificado) {
      CertFreeCertificateContext(certificado);
      certificado = nullptr;
    }
#endif
    corriendo.store(false);
  }
};

ServidorDirecto::ServidorDirecto() : p_(new Privado()) {}
ServidorDirecto::~ServidorDirecto() { detener(); }

bool ServidorDirecto::iniciar(const ServidorDirectoCfg& cfg, Autorizar autorizar, Aviso aviso,
                              std::string& error) {
  detener();
  p_->cfg = cfg;
  p_->autorizar = std::move(autorizar);
  p_->aviso = std::move(aviso);
  p_->parando.store(false);
  if (!p_->prepararTls(error)) return false;

  iniciarRedes();
  Socket s = socket(AF_INET, SOCK_STREAM, 0);
  if (s == SOCKET_MALO) {
    error = "no se pudo abrir el socket del servidor directo";
    return false;
  }
  int uno = 1;
  setsockopt(s, SOL_SOCKET, SO_REUSEADDR, (const char*)&uno, sizeof uno);
  sockaddr_in dir;
  memset(&dir, 0, sizeof dir);
  dir.sin_family = AF_INET;
  dir.sin_addr.s_addr = INADDR_ANY;
  dir.sin_port = htons((unsigned short)cfg.puerto);
  if (bind(s, (sockaddr*)&dir, sizeof dir) != 0) {
    error = "el puerto " + std::to_string(cfg.puerto) + " del servidor directo está ocupado";
    cerrarSocket(s);
    return false;
  }
  if (listen(s, 16) != 0) {
    error = "no se pudo escuchar en el puerto del servidor directo";
    cerrarSocket(s);
    return false;
  }
  p_->escucha = s;
  p_->corriendo.store(true);
  p_->hiloAcepta = std::thread([this] { p_->aceptar(); });
  p_->decir("servidor directo: escuchando en el puerto " + std::to_string(cfg.puerto) +
            (cfg.certRuta.empty() ? " sin TLS" : " con TLS"));
  return true;
}

void ServidorDirecto::detener() {
  if (!p_) return;
  p_->detener();
}

bool ServidorDirecto::andando() const { return p_ && p_->corriendo.load(); }
int ServidorDirecto::puerto() const { return p_ ? p_->cfg.puerto : 0; }

int ServidorDirecto::publicar(int kbps, const void* datos, size_t cuantos) {
  if (!p_ || !datos || cuantos == 0 || cuantos > (size_t)MAX_PAQUETE_DIRECTO) return 0;
  std::vector<std::shared_ptr<Privado::Cliente>> copia;
  {
    std::lock_guard<std::mutex> g(p_->candado);
    copia = p_->clientes;
  }
  int enviados = 0;
  for (auto& c : copia) {
    if (c->cerrado.load() || c->kbps.load() != kbps) continue;
    {
      std::lock_guard<std::mutex> g(c->candado);
      // Si el receptor se atrasó mucho, se tira lo más viejo: el audio en vivo no se acumula.
      if (c->pendientes.size() > 32) c->pendientes.pop_front();
      c->pendientes.push_back(std::vector<unsigned char>((const unsigned char*)datos,
                                                         (const unsigned char*)datos + cuantos));
    }
    c->aviso.notify_all();
    ++enviados;
  }
  return enviados;
}

std::vector<ClienteDirecto> ServidorDirecto::clientes() const {
  std::vector<ClienteDirecto> lista;
  if (!p_) return lista;
  std::lock_guard<std::mutex> g(p_->candado);
  for (const auto& c : p_->clientes) {
    if (c->cerrado.load()) continue;
    ClienteDirecto x;
    x.nombre = c->nombre;
    x.kbps = c->kbps.load();
    x.reloj = c->reloj;
    lista.push_back(x);
  }
  return lista;
}

bool ServidorDirecto::desconectar(const std::string& nombre) {
  if (!p_) return false;
  bool alguno = false;
  std::lock_guard<std::mutex> g(p_->candado);
  for (auto& c : p_->clientes) {
    if (c->nombre == nombre) {
      c->cerrado.store(true);
      c->aviso.notify_all();
      if (c->transporte) cerrarSocket(c->transporte->s);
      alguno = true;
    }
  }
  return alguno;
}

}  // namespace olp

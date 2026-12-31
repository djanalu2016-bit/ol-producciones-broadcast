// Servidor del puente para salir de CGNAT.
//
// La estación abre una conexión de salida hacia este servidor y la mantiene viva. Cada oyente que
// llega acá se convierte en un canal dentro de esa conexión, y la estación abre el canal contra su
// servidor de audio local. El servidor no entiende el audio: sólo pasa los bytes.
//
// Uso:
//   puente-servidor --puerto-estaciones 7800 --puerto-escucha 7801 --estaciones estaciones.txt
//
// estaciones.txt, una línea por estación:  nombre clave destino
//   nombre    corto, el mismo que pone la app en la pestaña Puente
//   clave     secreto compartido con la app
//   destino   a dónde abre los canales la estación, por ejemplo 127.0.0.1:9000
#include <olp/puente.h>

#include <arpa/inet.h>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <map>
#include <set>
#include <memory>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <string>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <unistd.h>
#include <vector>

namespace {

using olp::puente::Tipo;

long long ahoraMs() {
  struct timespec t;
  clock_gettime(CLOCK_MONOTONIC, &t);
  return (long long)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

void registro(const std::string& texto) {
  struct timespec t;
  clock_gettime(CLOCK_REALTIME, &t);
  struct tm tm;
  localtime_r(&t.tv_sec, &tm);
  printf("%02d:%02d:%02d %s\n", tm.tm_hour, tm.tm_min, tm.tm_sec, texto.c_str());
  fflush(stdout);
}

void cerrarFd(int& fd) {
  if (fd >= 0) close(fd);
  fd = -1;
}

void ajustar(int fd) {
  int uno = 1;
  setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &uno, sizeof uno);
  int f = fcntl(fd, F_GETFL, 0);
  fcntl(fd, F_SETFL, f | O_NONBLOCK);
}

bool sinDatos() {
  return errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR;
}

bool volcar(int fd, std::string& salida) {
  while (!salida.empty()) {
    ssize_t n = send(fd, salida.data(), salida.size(), MSG_NOSIGNAL);
    if (n > 0) {
      salida.erase(0, (size_t)n);
      continue;
    }
    if (n < 0 && (errno == EWOULDBLOCK || errno == EINPROGRESS)) return true;
    return false;
  }
  return true;
}

struct ConfigEstacion {
  std::string nombre, clave, destino;
};

std::vector<ConfigEstacion> cargarEstaciones(const std::string& ruta) {
  std::vector<ConfigEstacion> lista;
  FILE* f = fopen(ruta.c_str(), "r");
  if (!f) {
    registro("no se pudo abrir " + ruta);
    return lista;
  }
  char linea[1024];
  while (fgets(linea, sizeof linea, f)) {
    std::string l(linea);
    while (!l.empty() && (l.back() == '\n' || l.back() == '\r')) l.pop_back();
    if (l.empty() || l[0] == '#') continue;
    size_t a = l.find(' '), b = l.find(' ', a + 1);
    if (a == std::string::npos || b == std::string::npos) continue;
    ConfigEstacion c;
    c.nombre = l.substr(0, a);
    c.clave = l.substr(a + 1, b - a - 1);
    c.destino = l.substr(b + 1);
    lista.push_back(c);
  }
  fclose(f);
  return lista;
}

struct Canal;

struct Estacion {
  ConfigEstacion cfg;
  int fd = -1;
  std::string entrada, salida;
  long long ultimo = 0;
  std::set<unsigned int> canales;
};

struct Canal {
  unsigned int id = 0;
  int fd = -1;
  std::string entrada, salida;
  Estacion* est = nullptr;
  bool abierto = false;
  long long desde = 0;
};

struct Pendiente {
  int fd = -1;
  std::string entrada;
  bool esEstacion = false;
  long long desde = 0;
};

int abrirPuerto(int puerto) {
  int fd = socket(AF_INET, SOCK_STREAM, 0);
  if (fd < 0) return -1;
  int uno = 1;
  setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &uno, sizeof uno);
  sockaddr_in d;
  memset(&d, 0, sizeof d);
  d.sin_family = AF_INET;
  d.sin_addr.s_addr = INADDR_ANY;
  d.sin_port = htons((uint16_t)puerto);
  if (bind(fd, (sockaddr*)&d, sizeof d) != 0) {
    registro("no se pudo abrir el puerto " + std::to_string(puerto) + ": " + strerror(errno));
    close(fd);
    return -1;
  }
  listen(fd, 64);
  int f = fcntl(fd, F_GETFL, 0);
  fcntl(fd, F_SETFL, f | O_NONBLOCK);
  return fd;
}

}  // namespace

int main(int argc, char** argv) {
  int puertoEstaciones = 7800, puertoEscucha = 7801;
  std::string archivo = "estaciones.txt";
  for (int i = 1; i < argc; ++i) {
    std::string a = argv[i];
    if (a == "--puerto-estaciones" && i + 1 < argc) puertoEstaciones = atoi(argv[++i]);
    else if (a == "--puerto-escucha" && i + 1 < argc) puertoEscucha = atoi(argv[++i]);
    else if (a == "--estaciones" && i + 1 < argc) archivo = argv[++i];
    else {
      printf("Uso: %s --puerto-estaciones 7800 --puerto-escucha 7801 --estaciones estaciones.txt\n",
             argv[0]);
      return 2;
    }
  }

  std::vector<ConfigEstacion> configs = cargarEstaciones(archivo);
  if (configs.empty()) {
    registro("no hay estaciones en " + archivo + "; no arranca");
    return 1;
  }
  std::map<std::string, std::unique_ptr<Estacion>> estaciones;
  for (auto& c : configs) {
    auto e = std::make_unique<Estacion>();
    e->cfg = c;
    estaciones[c.nombre] = std::move(e);
    registro("estación " + c.nombre + " -> " + c.destino);
  }

  int fdEstaciones = abrirPuerto(puertoEstaciones);
  int fdEscucha = abrirPuerto(puertoEscucha);
  if (fdEstaciones < 0 || fdEscucha < 0) return 1;
  registro("puente escuchando: estaciones en " + std::to_string(puertoEstaciones) + ", oyentes en " +
           std::to_string(puertoEscucha));

  std::vector<Pendiente> pendientes;
  unsigned int siguienteCanal = 1;
  std::map<unsigned int, std::unique_ptr<Canal>> canales;

  auto cerrarCanal = [&](unsigned int id, const std::string& porQue) {
    auto it = canales.find(id);
    if (it == canales.end()) return;
    Canal* c = it->second.get();
    if (c->est && c->est->fd >= 0)
      c->est->salida += olp::puente::armarMarco(Tipo::Cerrar, id, std::string());
    cerrarFd(c->fd);
    if (c->est) c->est->canales.erase(id);
    registro("canal " + std::to_string(id) + " cerrado: " + porQue);
    canales.erase(it);
  };

  auto tirarEstacion = [&](Estacion* e, const std::string& porQue) {
    registro("estación " + e->cfg.nombre + " desconectada: " + porQue);
    std::vector<unsigned int> ids;
    for (unsigned int c : e->canales) ids.push_back(c);
    for (unsigned int id : ids) cerrarCanal(id, "la estación se fue");
    cerrarFd(e->fd);
    e->entrada.clear();
    e->salida.clear();
  };

  while (true) {
    fd_set r, w;
    FD_ZERO(&r);
    FD_ZERO(&w);
    int tope = 0;
    auto meter = [&](int fd, bool escribir) {
      if (fd < 0) return;
      FD_SET(fd, &r);
      if (escribir) FD_SET(fd, &w);
      if (fd > tope) tope = fd;
    };
    meter(fdEstaciones, false);
    meter(fdEscucha, false);
    for (auto& p : pendientes) meter(p.fd, false);
    for (auto& par : estaciones) {
      Estacion* e = par.second.get();
      meter(e->fd, !e->salida.empty());
    }
    for (auto& par : canales) meter(par.second->fd, !par.second->salida.empty());

    timeval tv{1, 0};
    int listos = select(tope + 1, &r, &w, nullptr, &tv);
    if (listos < 0 && errno != EINTR) {
      registro(std::string("select falló: ") + strerror(errno));
      break;
    }
    long long ahora = ahoraMs();

    // Conexiones nuevas: quedan pendientes hasta que llega el saludo completo.
    for (int fd : {fdEstaciones, fdEscucha}) {
      if (fd < 0 || !FD_ISSET(fd, &r)) continue;
      while (true) {
        int nuevo = accept(fd, nullptr, nullptr);
        if (nuevo < 0) break;
        ajustar(nuevo);
        Pendiente p;
        p.fd = nuevo;
        p.esEstacion = (fd == fdEstaciones);
        p.desde = ahora;
        pendientes.push_back(std::move(p));
      }
    }

    // Saludos.
    for (size_t i = 0; i < pendientes.size();) {
      Pendiente& p = pendientes[i];
      bool listo = false;
      if (FD_ISSET(p.fd, &r)) {
        char buf[1024];
        ssize_t n = recv(p.fd, buf, sizeof buf, 0);
        if (n < 0 && sinDatos()) {
          ++i;
          continue;
        }
        if (n <= 0) {
          cerrarFd(p.fd);
          pendientes.erase(pendientes.begin() + i);
          continue;
        }
        p.entrada.append(buf, (size_t)n);
      }
      size_t fin = p.entrada.find('\n');
      if (fin != std::string::npos) {
        std::string linea = p.entrada.substr(0, fin);
        if (!linea.empty() && linea.back() == '\r') linea.pop_back();
        std::string resto = p.entrada.substr(fin + 1);
        // Parte el saludo en palabras.
        std::vector<std::string> w2;
        size_t pos = 0;
        while (pos <= linea.size()) {
          size_t sp = linea.find(' ', pos);
          if (sp == std::string::npos) {
            w2.push_back(linea.substr(pos));
            break;
          }
          w2.push_back(linea.substr(pos, sp - pos));
          pos = sp + 1;
        }
        if (p.esEstacion) {
          if (w2.size() >= 4 && w2[0] == "OLPBRIDGE" && w2[1] == "1") {
            auto it = estaciones.find(w2[2]);
            if (it == estaciones.end() || it->second->cfg.clave != w2[3]) {
              std::string no = "NO estación o clave\n";
              send(p.fd, no.data(), no.size(), MSG_NOSIGNAL);
              registro("rechazada una estación que no coincide: " + w2[2]);
              cerrarFd(p.fd);
              pendientes.erase(pendientes.begin() + i);
              continue;
            }
            Estacion* e = it->second.get();
            if (e->fd >= 0) tirarEstacion(e, "se conectó otra vez");
            e->fd = p.fd;
            e->entrada = resto;
            e->ultimo = ahora;
            if (w2.size() >= 5 && !w2[4].empty()) e->cfg.destino = w2[4];
            std::string ok = "OK\n";
            send(p.fd, ok.data(), ok.size(), MSG_NOSIGNAL);
            registro("estación " + e->cfg.nombre + " conectada, destino " + e->cfg.destino);
            p.fd = -1;
            pendientes.erase(pendientes.begin() + i);
            continue;
          }
        } else {
          if (w2.size() >= 4 && w2[0] == "OLPESCUCHA" && w2[1] == "1") {
            auto it = estaciones.find(w2[2]);
            if (it == estaciones.end() || it->second->cfg.clave != w2[3]) {
              std::string no = "NO estación o clave\n";
              send(p.fd, no.data(), no.size(), MSG_NOSIGNAL);
              cerrarFd(p.fd);
              pendientes.erase(pendientes.begin() + i);
              continue;
            }
            Estacion* e = it->second.get();
            if (e->fd < 0) {
              std::string no = "NO la estación no está conectada\n";
              send(p.fd, no.data(), no.size(), MSG_NOSIGNAL);
              registro("oyente rechazado: " + e->cfg.nombre + " no está conectada");
              cerrarFd(p.fd);
              pendientes.erase(pendientes.begin() + i);
              continue;
            }
            auto c = std::make_unique<Canal>();
            c->id = siguienteCanal++;
            c->fd = p.fd;
            c->est = e;
            c->entrada = resto;
            c->desde = ahora;
            unsigned int id = c->id;
            canales[id] = std::move(c);
            e->canales.insert(id);
            e->salida += olp::puente::armarMarco(Tipo::Abrir, id, e->cfg.destino);
            std::string ok = "OK\n";
            send(p.fd, ok.data(), ok.size(), MSG_NOSIGNAL);
            registro("oyente " + std::to_string(id) + " para " + e->cfg.nombre + ", pide el canal");
            p.fd = -1;
            pendientes.erase(pendientes.begin() + i);
            continue;
          }
        }
        std::string no = "NO saludo desconocido\n";
        send(p.fd, no.data(), no.size(), MSG_NOSIGNAL);
        cerrarFd(p.fd);
        pendientes.erase(pendientes.begin() + i);
        continue;
      }
      if (ahora - p.desde > 10000) {
        registro("un saludo no llegó a tiempo, se cierra");
        cerrarFd(p.fd);
        pendientes.erase(pendientes.begin() + i);
        continue;
      }
      ++i;
    }

    // La estación: marcos que llegan.
    for (auto& par : estaciones) {
      Estacion* e = par.second.get();
      if (e->fd < 0) continue;
      if (!e->salida.empty() && FD_ISSET(e->fd, &w)) {
        if (!volcar(e->fd, e->salida)) {
          tirarEstacion(e, "no acepta escritura");
          continue;
        }
      }
      if (!FD_ISSET(e->fd, &r)) continue;
      char buf[8192];
      ssize_t n = recv(e->fd, buf, sizeof buf, 0);
      if (n < 0 && sinDatos()) continue;
      if (n <= 0) {
        tirarEstacion(e, "cerró la conexión");
        continue;
      }
      e->entrada.append(buf, (size_t)n);
      e->ultimo = ahora;
      size_t usado = 0;
      Tipo tipo;
      unsigned int canal = 0;
      std::string datos;
      bool roto = false;
      while (true) {
        olp::puente::Marco m = olp::puente::leerMarco(e->entrada, usado, tipo, canal, datos);
        if (m == olp::puente::Marco::Falta) break;
        if (m == olp::puente::Marco::Roto) {
          roto = true;
          break;
        }
        e->entrada.erase(0, usado);
        if (tipo == Tipo::Abierto) {
          auto it = canales.find(canal);
          if (it != canales.end()) {
            it->second->abierto = true;
            it->second->est = e;
            e->canales.insert(canal);
            registro("canal " + std::to_string(canal) + " abierto en " + e->cfg.nombre);
          }
        } else if (tipo == Tipo::Falla) {
          auto it = canales.find(canal);
          if (it != canales.end()) {
            registro("la estación no pudo abrir el canal " + std::to_string(canal) + ": " + datos);
            cerrarFd(it->second->fd);
            if (it->second->est) it->second->est->canales.erase(canal);
            canales.erase(it);
          }
        } else if (tipo == Tipo::Datos) {
          auto it = canales.find(canal);
          if (it != canales.end()) it->second->salida += datos;
        } else if (tipo == Tipo::Cerrar) {
          cerrarCanal(canal, "la estación cerró el canal");
        } else if (tipo == Tipo::Latido) {
          e->salida += olp::puente::armarMarco(Tipo::LatidoOk, 0, std::string());
        }
      }
      if (roto) tirarEstacion(e, "mandó algo que no se entiende");
    }

    // Los oyentes: datos hacia la estación.
    std::vector<unsigned int> cerrar;
    for (auto& par : canales) {
      Canal* c = par.second.get();
      if (c->fd < 0) continue;
      if (!c->salida.empty() && FD_ISSET(c->fd, &w)) {
        if (!volcar(c->fd, c->salida)) {
          cerrar.push_back(c->id);
          continue;
        }
      }
      if (!FD_ISSET(c->fd, &r)) continue;
      char buf[8192];
      ssize_t n = recv(c->fd, buf, sizeof buf, 0);
      if (n < 0 && sinDatos()) continue;
      if (n <= 0) {
        cerrar.push_back(c->id);
        continue;
      }
      if (!c->abierto) {
        // Todavía no está abierto: se guarda para no perder el principio.
        if (c->entrada.size() < 65536) c->entrada.append(buf, (size_t)n);
        continue;
      }
      if (c->entrada.size() > 0) {
        c->est->salida += olp::puente::armarMarco(Tipo::Datos, c->id, c->entrada);
        c->entrada.clear();
      }
      c->est->salida += olp::puente::armarMarco(Tipo::Datos, c->id, buf, (size_t)n);
    }
    for (unsigned int id : cerrar) cerrarCanal(id, "el oyente se fue");

    // Cuando un canal se abre, se manda lo que el oyente ya había mandado.
    for (auto& par : canales) {
      Canal* c = par.second.get();
      if (c->abierto && !c->entrada.empty()) {
        c->est->salida += olp::puente::armarMarco(Tipo::Datos, c->id, c->entrada);
        c->entrada.clear();
      }
    }

    // Estaciones que dejaron de dar señales.
    for (auto& par : estaciones) {
      Estacion* e = par.second.get();
      if (e->fd >= 0 && ahora - e->ultimo > 60000) tirarEstacion(e, "dejó de dar señales");
    }
  }

  for (auto& par : canales) cerrarFd(par.second->fd);
  for (auto& par : estaciones) cerrarFd(par.second->fd);
  cerrarFd(fdEstaciones);
  cerrarFd(fdEscucha);
  return 0;
}

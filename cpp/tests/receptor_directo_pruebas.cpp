// Prueba de punta a punta: servidor directo y receptor en el mismo proceso, sin red externa.
#include <olp/receptor_directo.h>
#include <olp/servidor_directo.h>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <thread>
#include <vector>

int main() {
  olp::ServidorDirectoCfg scfg;
  scfg.usar = true;
  scfg.puerto = 19100;
  olp::ServidorDirecto servidor;
  std::string error;
  bool arranco = servidor.iniciar(
      scfg,
      [](const std::string& u, const std::string& c, int kbps) {
        return u == "ana" && c == "secreta" && kbps == 96;
      },
      [](const std::string& t) { printf("servidor: %s\n", t.c_str()); }, error);
  if (!arranco) { printf("no arrancó: %s\n", error.c_str()); return 1; }

  std::atomic<int> recibidos{0};
  olp::ReceptorDirectoCfg rcfg;
  rcfg.servidor = "127.0.0.1";
  rcfg.puerto = 19100;
  rcfg.usuario = "ana";
  rcfg.clave = "secreta";
  rcfg.kbps = 96;
  olp::ReceptorDirecto receptor;
  bool conecto = receptor.conectar(
      rcfg, [&](const unsigned char* d, size_t n) {
        if (n >= 4 && d[0] == 'A' && d[1] == 'U' && d[2] == 'D' && d[3] == 'I') recibidos++;
      },
      [](const std::string& t) { printf("receptor: %s\n", t.c_str()); }, error);
  if (!conecto) { printf("no conectó: %s\n", error.c_str()); servidor.detener(); return 1; }

  for (int i = 0; i < 30; ++i) {
    std::vector<unsigned char> p(200, 0);
    p[0] = 'A'; p[1] = 'U'; p[2] = 'D'; p[3] = 'I';
    servidor.publicar(96, p.data(), p.size());
    std::this_thread::sleep_for(std::chrono::milliseconds(60));
  }
  std::this_thread::sleep_for(std::chrono::milliseconds(300));
  printf("paquetes recibidos: %d de 30\n", recibidos.load());
  printf("desfase del reloj: %lld us\n", receptor.desfaseMicrosegundos());
  receptor.desconectar();
  servidor.detener();
  return recibidos.load() >= 29 ? 0 : 2;
}

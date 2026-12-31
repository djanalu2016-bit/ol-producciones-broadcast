// Prueba de consola del servidor directo: levanta el servidor, publica paquetes y muestra qué pasa.
// Uso: servidor-directo-pruebas <puerto> <segundos>
#include <olp/servidor_directo.h>
#include <cstdio>
#include <cstdlib>
#include <chrono>
#include <thread>
#include <vector>

int main(int argc, char** argv) {
  int puerto = argc > 1 ? atoi(argv[1]) : 19000;
  int segundos = argc > 2 ? atoi(argv[2]) : 8;
  olp::ServidorDirectoCfg cfg;
  cfg.usar = true;
  cfg.puerto = puerto;
  olp::ServidorDirecto servidor;
  std::string error;
  bool bien = servidor.iniciar(
      cfg,
      [](const std::string& usuario, const std::string& clave, int kbps) {
        printf("autorizar %s kbps=%d\n", usuario.c_str(), kbps);
        fflush(stdout);
        return usuario == "ana" && clave == "secreta" && kbps > 0 && kbps <= 128;
      },
      [](const std::string& t) { printf("aviso: %s\n", t.c_str()); fflush(stdout); },
      error);
  if (!bien) {
    printf("no arrancó: %s\n", error.c_str());
    return 1;
  }
  for (int i = 0; i < segundos * 10; ++i) {
    // publica un paquete de 160 bytes a 96 kbps cada 100 ms
    std::vector<unsigned char> paquete(160, (unsigned char)(i & 0xFF));
    paquete[0] = 'A'; paquete[1] = 'U'; paquete[2] = 'D'; paquete[3] = 'I';
    servidor.publicar(96, paquete.data(), paquete.size());
    if (i % 20 == 0) {
      auto lista = servidor.clientes();
      printf("clientes: %zu\n", lista.size());
      fflush(stdout);
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
  }
  servidor.detener();
  printf("fin\n");
  return 0;
}

// Herramienta de consola: levanta el lado de la estación del puente y muestra qué pasa.
// Uso: puente-estacion <servidor> <puerto> <estación> <clave> <destino> [segundos]
#include <olp/puente.h>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <thread>
#include <chrono>

int main(int argc, char** argv) {
  if (argc < 6) {
    printf("Uso: %s servidor puerto estación clave destino [segundos]\n", argv[0]);
    return 2;
  }
  olp::PuenteCfg cfg;
  cfg.usar = true;
  cfg.servidor = argv[1];
  cfg.puerto = atoi(argv[2]);
  cfg.estacion = argv[3];
  cfg.clave = argv[4];
  cfg.destino = argv[5];
  int segundos = argc > 6 ? atoi(argv[6]) : 15;
  olp::Puente puente;
  puente.iniciar(cfg, [](const std::string& t) { printf("aviso: %s\n", t.c_str()); fflush(stdout); });
  for (int i = 0; i < segundos * 10; ++i) {
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
  }
  printf("estado final: %s, canales %d\n", puente.estado().c_str(), puente.canalesAbiertos());
  puente.detener();
  return 0;
}

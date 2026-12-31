#include <olp/flujo_http.h>
#include <olp/lector_flujo.h>
#include <cstdio>
int main() {
  olp::FlujoHttp con; std::string err;
  if (!con.abrir("http://127.0.0.1:8731/emisora", 4000, err)) { printf("no abrio: %s\n", err.c_str()); return 1; }
  olp::LectorFlujo lec; std::vector<unsigned char> datos, marco; int n = 0; std::string ultimo;
  while (con.leer(datos)) {
    lec.agregar(datos.data(), datos.size());
    while (lec.siguienteMarco(marco)) { n++; if (!lec.titulo().empty()) ultimo = lec.titulo(); }
  }
  printf("marcos=%d ultimo titulo=[%s]\n", n, ultimo.c_str());
  return (n == 4 && ultimo.rfind("Emisora - Tema", 0) == 0) ? 0 : 2;
}

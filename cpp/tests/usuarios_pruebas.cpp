// Pruebas de los usuarios de oyentes y de PBKDF2-HMAC-SHA1. Corren en cualquier máquina.
// Los cuatro primeros vectores son los publicados en el RFC 6070, para no confiar en la
// implementación propia sin comprobación externa.
#include <olp/usuarios.h>
#include <cstdio>
#include <string>
#include <vector>
using namespace olp;

static int total = 0, fallos = 0;
#define VERIF(cond, texto) do { total++; if (!(cond)) { fallos++; std::printf("FALLA %s (linea %d)\n", texto, __LINE__); } } while (0)

static std::string hex(const std::string& datos) {
  static const char* t = "0123456789abcdef";
  std::string s;
  for (unsigned char c : datos) { s += t[c >> 4]; s += t[c & 15]; }
  return s;
}

int main() {
  // 1. Vectores del RFC 6070.
  VERIF(hex(pbkdf2Sha1("password", "salt", 1, 20)) == "0c60c80f961f0e71f3a9b524af6012062fe037a6", "RFC 6070, 1 vuelta");
  VERIF(hex(pbkdf2Sha1("password", "salt", 2, 20)) == "ea6c014dc72d6f8ccd1ed92ace1d41f0d8de8957", "RFC 6070, 2 vueltas");
  VERIF(hex(pbkdf2Sha1("password", "salt", 4096, 20)) == "4b007901b765489abead49d926f721d065a429c1", "RFC 6070, 4096 vueltas");
  VERIF(hex(pbkdf2Sha1("passwordPASSWORDpassword", "saltSALTsaltSALTsaltSALTsaltSALTsalt", 4096, 25)) ==
            "3d2eec4fe41c849b80c8d83662c0e44a8b291a964cf2f07038", "RFC 6070, clave y sal largas");

  // 2. Base64 de ida y vuelta.
  const std::string crudo = "hola mundo, 0123456789";
  const std::string codificado = base64De((const unsigned char*)crudo.data(), crudo.size());
  VERIF(codificado == "aG9sYSBtdW5kbywgMDEyMzQ1Njc4OQ==", "base64 conocido");
  const std::vector<unsigned char> vuelta = base64A(codificado);
  VERIF(std::string((const char*)vuelta.data(), vuelta.size()) == crudo, "base64 de ida y vuelta");

  // 3. Alta y comprobación de un usuario, con el formato de la 1.0.51.
  const std::string entrada = nuevoUsuario("ana", "clave-segura");
  std::printf("entrada: %s\n", entrada.c_str());
  VERIF(nombreDeUsuario(entrada) == "ana", "el nombre se lee de la entrada");
  VERIF(entrada.find('|') == 3, "formato usuario|sal|huella");
  VERIF(entrada.find('|', 4) != std::string::npos, "hay dos separadores");
  VERIF(entrada.find("clave-segura") == std::string::npos, "la clave no queda guardada");
  VERIF(entrada.size() > 60, "la entrada lleva sal y huella");
  VERIF(nuevoUsuario("ana", "clave-segura") != entrada, "cada alta usa una sal distinta");

  const std::vector<std::string> lista = {entrada};
  VERIF(verificarUsuario(lista, "ana", "clave-segura"), "la clave correcta entra");
  VERIF(!verificarUsuario(lista, "ana", "clave-segura "), "una clave parecida no entra");
  VERIF(!verificarUsuario(lista, "ana", "Clave-segura"), "mayúsculas distintas no entran");
  VERIF(!verificarUsuario(lista, "beto", "clave-segura"), "otro usuario no entra");
  VERIF(!verificarUsuario({}, "ana", "clave-segura"), "lista vacía no deja entrar");
  VERIF(!verificarUsuario({"ana", "ana|", "ana||", "|x|y"}, "ana", "clave-segura"), "entradas rotas no dejan entrar");

  // 4. Un nombre con el separador adentro no rompe el formato.
  const std::string raro = nuevoUsuario("an|a", "clave");
  VERIF(nombreDeUsuario(raro) == "ana", "el separador se saca del nombre");
  VERIF(verificarUsuario({raro}, "ana", "clave"), "y el usuario queda utilizable");

  // 5. Varios usuarios: cada uno con su clave.
  const std::vector<std::string> varios = {nuevoUsuario("ana", "uno"), nuevoUsuario("beto", "dos")};
  VERIF(verificarUsuario(varios, "ana", "uno"), "ana con su clave");
  VERIF(verificarUsuario(varios, "beto", "dos"), "beto con su clave");
  VERIF(!verificarUsuario(varios, "ana", "dos"), "ana no entra con la clave de beto");
  VERIF(!verificarUsuario(varios, "beto", "uno"), "beto no entra con la clave de ana");

  // 6. Una entrada con la huella cambiada en un byte no deja entrar.
  std::string tocada = entrada;
  // Se cambia el PRIMER carácter de la huella, no uno del final: los últimos caracteres de un
  // base64 llevan bits de relleno que se descartan al decodificar, así que tocarlos a veces no
  // cambia ni un byte y la prueba fallaba de vez en cuando sin que hubiera nada roto.
  const std::size_t barraHuella = tocada.rfind('|');
  const std::size_t posicion = barraHuella + 1;
  tocada[posicion] = tocada[posicion] == 'A' ? 'B' : 'A';
  VERIF(!verificarUsuario({tocada}, "ana", "clave-segura"), "una huella tocada no deja entrar");

  std::printf("%d pruebas, %d fallidas\n", total, fallos);
  return fallos == 0 ? 0 : 1;
}

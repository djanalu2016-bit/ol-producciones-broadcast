// Usuarios de oyentes. Sin nada de Windows: se puede probar en cualquier máquina, y las pruebas
// comparan contra los vectores publicados de PBKDF2-HMAC-SHA1 (RFC 6070).
#include <olp/usuarios.h>
#include <cstdint>
#include <cstring>
#include <random>
#include <vector>
namespace olp {
namespace {

struct Sha1 {
  std::uint32_t h[5] = {0x67452301u, 0xEFCDAB89u, 0x98BADCFEu, 0x10325476u, 0xC3D2E1F0u};
  std::uint64_t total = 0;
  unsigned char bloque[64];
  std::size_t enBloque = 0;

  static std::uint32_t rol(std::uint32_t v, int n) { return (v << n) | (v >> (32 - n)); }

  void comprimir(const unsigned char* p) {
    std::uint32_t w[80];
    for (int i = 0; i < 16; i++)
      w[i] = ((std::uint32_t)p[i * 4] << 24) | ((std::uint32_t)p[i * 4 + 1] << 16) |
             ((std::uint32_t)p[i * 4 + 2] << 8) | (std::uint32_t)p[i * 4 + 3];
    for (int i = 16; i < 80; i++) w[i] = rol(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
    std::uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4];
    for (int i = 0; i < 80; i++) {
      std::uint32_t f, k;
      if (i < 20) { f = (b & c) | (~b & d); k = 0x5A827999u; }
      else if (i < 40) { f = b ^ c ^ d; k = 0x6ED9EBA1u; }
      else if (i < 60) { f = (b & c) | (b & d) | (c & d); k = 0x8F1BBCDCu; }
      else { f = b ^ c ^ d; k = 0xCA62C1D6u; }
      const std::uint32_t t = rol(a, 5) + f + e + k + w[i];
      e = d; d = c; c = rol(b, 30); b = a; a = t;
    }
    h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e;
  }

  void comer(const unsigned char* datos, std::size_t cuantos) {
    total += cuantos;
    while (cuantos > 0) {
      const std::size_t cuanto = cuantos < 64 - enBloque ? cuantos : 64 - enBloque;
      std::memcpy(bloque + enBloque, datos, cuanto);
      enBloque += cuanto; datos += cuanto; cuantos -= cuanto;
      if (enBloque == 64) { comprimir(bloque); enBloque = 0; }
    }
  }

  std::string terminar() {
    const std::uint64_t bits = total * 8;
    const unsigned char uno = 0x80;
    comer(&uno, 1);
    const unsigned char cero = 0;
    while (enBloque != 56) comer(&cero, 1);
    unsigned char largo[8];
    for (int i = 0; i < 8; i++) largo[i] = (unsigned char)((bits >> (56 - 8 * i)) & 0xFF);
    comer(largo, 8);
    std::string salida(20, '\0');
    for (int i = 0; i < 5; i++) {
      salida[i * 4 + 0] = (char)((h[i] >> 24) & 0xFF);
      salida[i * 4 + 1] = (char)((h[i] >> 16) & 0xFF);
      salida[i * 4 + 2] = (char)((h[i] >> 8) & 0xFF);
      salida[i * 4 + 3] = (char)(h[i] & 0xFF);
    }
    return salida;
  }
};

std::string hmacSha1(const std::string& clave, const std::string& mensaje) {
  unsigned char k[64];
  std::memset(k, 0, sizeof k);
  if (clave.size() > 64) {
    Sha1 s; s.comer((const unsigned char*)clave.data(), clave.size());
    const std::string corta = s.terminar();
    std::memcpy(k, corta.data(), corta.size());
  } else {
    std::memcpy(k, clave.data(), clave.size());
  }
  std::string interno(64, '\0'), externo(64, '\0');
  for (int i = 0; i < 64; i++) { interno[i] = (char)(k[i] ^ 0x36); externo[i] = (char)(k[i] ^ 0x5C); }
  Sha1 a; a.comer((const unsigned char*)interno.data(), interno.size());
  a.comer((const unsigned char*)mensaje.data(), mensaje.size());
  const std::string paso = a.terminar();
  Sha1 b; b.comer((const unsigned char*)externo.data(), externo.size());
  b.comer((const unsigned char*)paso.data(), paso.size());
  return b.terminar();
}

}  // namespace

std::string pbkdf2Sha1(const std::string& clave, const std::string& sal, int vueltas, int bytes) {
  if (bytes <= 0) return "";
  if (vueltas < 1) vueltas = 1;
  std::string salida;
  salida.reserve((std::size_t)bytes);
  for (std::uint32_t bloque = 1; salida.size() < (std::size_t)bytes; bloque++) {
    std::string semilla = sal;
    semilla.push_back((char)((bloque >> 24) & 0xFF));
    semilla.push_back((char)((bloque >> 16) & 0xFF));
    semilla.push_back((char)((bloque >> 8) & 0xFF));
    semilla.push_back((char)(bloque & 0xFF));
    std::string u = hmacSha1(clave, semilla);
    std::string t = u;
    for (int i = 1; i < vueltas; i++) {
      u = hmacSha1(clave, u);
      for (std::size_t j = 0; j < t.size(); j++) t[j] = (char)(t[j] ^ u[j]);
    }
    salida += t;
  }
  salida.resize((std::size_t)bytes);
  return salida;
}

std::string base64De(const unsigned char* datos, std::size_t cuantos) {
  static const char* tabla = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  std::string salida;
  salida.reserve((cuantos + 2) / 3 * 4);
  for (std::size_t i = 0; i < cuantos; i += 3) {
    const unsigned int a = datos[i];
    const unsigned int b = i + 1 < cuantos ? datos[i + 1] : 0;
    const unsigned int c = i + 2 < cuantos ? datos[i + 2] : 0;
    const unsigned int trio = (a << 16) | (b << 8) | c;
    salida += tabla[(trio >> 18) & 63];
    salida += tabla[(trio >> 12) & 63];
    salida += i + 1 < cuantos ? tabla[(trio >> 6) & 63] : '=';
    salida += i + 2 < cuantos ? tabla[trio & 63] : '=';
  }
  return salida;
}

std::vector<unsigned char> base64A(const std::string& texto) {
  static const char* tabla = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  std::vector<unsigned char> salida;
  int valor = 0, bits = -8;
  for (char ch : texto) {
    if (ch == '=') break;
    const char* pos = std::strchr(tabla, ch);
    if (pos == nullptr) continue;
    valor = (valor << 6) + (int)(pos - tabla);
    bits += 6;
    if (bits >= 0) { salida.push_back((unsigned char)((valor >> bits) & 0xFF)); bits -= 8; }
  }
  return salida;
}

std::string nombreDeUsuario(const std::string& entrada) {
  const std::size_t barra = entrada.find('|');
  return barra == std::string::npos ? entrada : entrada.substr(0, barra);
}

std::string nuevoUsuario(const std::string& usuario, const std::string& clave) {
  std::string nombre;
  for (char c : usuario) if (c != '|') nombre += c;
  std::random_device azar;
  unsigned char sal[16];
  for (unsigned char& b : sal) b = (unsigned char)(azar() & 0xFF);
  const std::string huella = pbkdf2Sha1(clave, std::string((const char*)sal, sizeof sal), 10000, 32);
  return nombre + "|" + base64De(sal, sizeof sal) + "|" +
         base64De((const unsigned char*)huella.data(), huella.size());
}

bool verificarUsuario(const std::vector<std::string>& usuarios, const std::string& usuario, const std::string& clave) {
  for (const std::string& entrada : usuarios) {
    const std::size_t b1 = entrada.find('|');
    if (b1 == std::string::npos) continue;
    const std::size_t b2 = entrada.find('|', b1 + 1);
    if (b2 == std::string::npos) continue;
    if (entrada.substr(0, b1) != usuario) continue;
    const std::vector<unsigned char> sal = base64A(entrada.substr(b1 + 1, b2 - b1 - 1));
    const std::vector<unsigned char> guardada = base64A(entrada.substr(b2 + 1));
    if (sal.empty() || guardada.empty()) return false;
    const std::string calculada =
        pbkdf2Sha1(clave, std::string((const char*)sal.data(), sal.size()), 10000, (int)guardada.size());
    if (calculada.size() != guardada.size()) return false;
    unsigned char diferencia = 0;   // sin cortar en el primer byte distinto
    for (std::size_t i = 0; i < guardada.size(); i++)
      diferencia |= (unsigned char)((unsigned char)calculada[i] ^ guardada[i]);
    return diferencia == 0;
  }
  return false;
}
}

#pragma once
// Usuarios de oyentes del servidor integrado, con el mismo formato que la versión C# (1.0.51):
// cada entrada es "usuario|sal en base64|huella en base64", y la huella es PBKDF2-HMAC-SHA1 con
// 10.000 vueltas y 32 bytes, que es lo que da Rfc2898DeriveBytes(clave, sal, 10000) en .NET.
// La contraseña no se guarda: no se puede leer después, solo comprobar.
#include <string>
#include <vector>
namespace olp {
// Arma una entrada nueva con una sal al azar. El nombre pierde los caracteres '|' (el separador).
std::string nuevoUsuario(const std::string& usuario, const std::string& clave);
// Comprueba usuario y clave contra la lista. Compara sin cortar en el primer byte distinto.
bool verificarUsuario(const std::vector<std::string>& usuarios, const std::string& usuario, const std::string& clave);
// Nombre visible de una entrada ("ana|...|..." devuelve "ana").
std::string nombreDeUsuario(const std::string& entrada);
// Piezas sueltas, para las pruebas y para quien necesite el mismo cálculo.
std::string pbkdf2Sha1(const std::string& clave, const std::string& sal, int vueltas, int bytes);
std::string base64De(const unsigned char* datos, std::size_t cuantos);
std::vector<unsigned char> base64A(const std::string& texto);
}

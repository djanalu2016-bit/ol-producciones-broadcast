#pragma once
// Descarga HTTP/HTTPS mínima con WinINet (parte de Windows, sin dependencias).
#include <string>
namespace olp {
// Descarga una URL y devuelve su contenido (vacío si falla). timeoutMs por fase.
std::string httpGet(const std::wstring& url, int timeoutMs = 15000);
}

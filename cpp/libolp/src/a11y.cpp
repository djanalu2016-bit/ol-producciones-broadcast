#ifdef _WIN32
#include <olp/a11y.h>
#include <oleacc.h>
namespace olp {
bool ocultarAlLector(HWND c) {
  IAccPropServices* s = nullptr;
  if (FAILED(CoCreateInstance(CLSID_AccPropServices, nullptr, CLSCTX_INPROC_SERVER,
                              IID_IAccPropServices, (void**)&s)) || !s) return false;
  VARIANT v;
  VariantInit(&v);
  v.vt = VT_I4;
  v.lVal = STATE_SYSTEM_INVISIBLE;
  const HRESULT hr = s->SetHwndProp(c, OBJID_CLIENT, CHILDID_SELF, PROPID_ACC_STATE, v);
  VariantClear(&v);
  s->Release();
  return SUCCEEDED(hr);
}

bool setAccessibleName(HWND c, const wchar_t* nombre) {
  IAccPropServices* s = nullptr;
  if (FAILED(CoCreateInstance(CLSID_AccPropServices, nullptr, CLSCTX_INPROC_SERVER, IID_IAccPropServices, (void**)&s)) || !s) return false;
  HRESULT hr = s->SetHwndPropStr(c, OBJID_CLIENT, CHILDID_SELF, PROPID_ACC_NAME, nombre);
  s->Release();
  return SUCCEEDED(hr);
}
}


#else
// Linux: los nombres accesibles se exponen por AT-SPI, que todavía no está integrado.
// Se devuelve false para que quien llame sepa que el nombre no quedó puesto.
#include <olp/a11y.h>
namespace olp {
bool setAccessibleName(void* control, const char* nombre) { (void)control; (void)nombre; return false; }
bool ocultarAlLector(void* control) { (void)control; return false; }
}
#endif

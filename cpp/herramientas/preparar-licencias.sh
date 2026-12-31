#!/bin/bash
# Prepara la carpeta Licencias que va dentro del instalador, y la biblioteca de MP3.
# Rehace todo desde cero: baja el paquete oficial de LAME 3.100, compila la DLL para Windows x64
# y copia los textos de licencia que vienen con wxWidgets y con nuestros decodificadores.
# Uso:  bash herramientas/preparar-licencias.sh /ruta/a/zig /ruta/donde/trabajar
set -e
ZIG="${1:?falta la ruta de zig}"
TRABAJO="${2:-/tmp/lame}"
RAIZ="$(cd "$(dirname "$0")/.." && pwd)"
mkdir -p "$TRABAJO" && cd "$TRABAJO"

if [ ! -f lame-3.100.tar.gz ]; then
  curl -sL -o lame-3.100.tar.gz "https://downloads.sourceforge.net/project/lame/lame/3.100/lame-3.100.tar.gz"
fi
echo "sha256 del paquete: $(sha256sum lame-3.100.tar.gz | cut -d' ' -f1)"
tar xzf lame-3.100.tar.gz

mkdir -p "$RAIZ/../licencias/LAME/fuente" "$RAIZ/../licencias/wxWidgets"
LIC="$RAIZ/../licencias"
cp lame-3.100.tar.gz "$LIC/LAME/fuente/"
cp lame-3.100/COPYING "$LIC/LAME/COPYING-3.100.txt"
curl -sL -o "$LIC/LAME/LGPL-2.1.txt" "https://www.gnu.org/licenses/old-licenses/lgpl-2.1.txt"

# Configuración mínima: sólo el codificador, sin el decodificador (que en LAME es GPL).
cat > "$LIC/LAME/fuente/config.h" <<'CFG'
#define STDC_HEADERS 1
#define HAVE_STDINT_H 1
#define HAVE_INTTYPES_H 1
#define HAVE_LIMITS_H 1
#define HAVE_STRING_H 1
#define HAVE_STDLIB_H 1
#define HAVE_ERRNO_H 1
#define HAVE_FCNTL_H 1
#define HAVE_SYS_TYPES_H 1
#define HAVE_SYS_STAT_H 1
#define HAVE_MEMCPY 1
#define HAVE_STRCHR 1
#define HAVE_SNPRINTF 1
#define HAVE_VSNPRINTF 1
#define HAVE_STRTOL 1
#define HAVE_LONG_DOUBLE 1
#define PROTOTYPES 1
#define NDEBUG 1
#define PACKAGE "lame"
#define VERSION "3.100"
#define LAME_LIBRARY_BUILD 1
#include <stdint.h>
typedef float ieee754_float32_t;
typedef double ieee754_float64_t;
typedef long double ieee854_float80_t;
CFG

# Sólo las funciones del codificador: se sacan las del decodificador y las de HIP.
grep -vE "^hip_|^lame_decode|^lame_init_old" lame-3.100/include/libmp3lame.sym > "$LIC/LAME/fuente/sym-filtrado.txt"
{ echo "LIBRARY libmp3lame-0.dll"; echo "EXPORTS"; cat "$LIC/LAME/fuente/sym-filtrado.txt"; } > "$LIC/LAME/fuente/libmp3lame.def"

cd lame-3.100
"$ZIG" cc -target x86_64-windows-gnu -O2 -shared -DHAVE_CONFIG_H \
  -I"$LIC/LAME/fuente" -Iinclude -Ilibmp3lame \
  libmp3lame/VbrTag.c libmp3lame/bitstream.c libmp3lame/encoder.c libmp3lame/fft.c \
  libmp3lame/gain_analysis.c libmp3lame/id3tag.c libmp3lame/lame.c libmp3lame/newmdct.c \
  libmp3lame/presets.c libmp3lame/psymodel.c libmp3lame/quantize.c libmp3lame/quantize_pvt.c \
  libmp3lame/reservoir.c libmp3lame/set_get.c libmp3lame/tables.c libmp3lame/takehiro.c \
  libmp3lame/util.c libmp3lame/vbrquantize.c libmp3lame/version.c libmp3lame/mpglib_interface.c \
  "$LIC/LAME/fuente/libmp3lame.def" -o "$TRABAJO/libmp3lame-0.dll"
echo "DLL lista: $TRABAJO/libmp3lame-0.dll  sha256 $(sha256sum "$TRABAJO/libmp3lame-0.dll" | cut -d' ' -f1)"

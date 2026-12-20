# Compilar para Windows desde Linux con Zig.
# Zig se instala con: pip install ziglang
# CMake no acepta una lista con punto y coma como compilador, así que se usan
# los dos guiones de esta carpeta, que envuelven a Zig.
# Uso: cmake -S cpp -B build -DCMAKE_TOOLCHAIN_FILE=cpp/toolchain/zig-windows-x64.cmake
set(CMAKE_SYSTEM_NAME Windows)
set(CMAKE_SYSTEM_PROCESSOR x86_64)
get_filename_component(_olp_tc "${CMAKE_CURRENT_LIST_FILE}" DIRECTORY)
set(CMAKE_C_COMPILER "${_olp_tc}/zigcc.sh")
set(CMAKE_CXX_COMPILER "${_olp_tc}/zigcxx.sh")
set(CMAKE_C_COMPILER_TARGET x86_64-windows-gnu)
set(CMAKE_CXX_COMPILER_TARGET x86_64-windows-gnu)

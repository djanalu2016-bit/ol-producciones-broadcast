# Compilar para Windows desde Linux con Zig: cmake -DCMAKE_TOOLCHAIN_FILE=toolchain/zig-windows-x64.cmake ..
set(CMAKE_SYSTEM_NAME Windows)
set(CMAKE_SYSTEM_PROCESSOR x86_64)
set(CMAKE_C_COMPILER "python3;-m;ziglang;cc;-target;x86_64-windows-gnu")
set(CMAKE_CXX_COMPILER "python3;-m;ziglang;c++;-target;x86_64-windows-gnu")

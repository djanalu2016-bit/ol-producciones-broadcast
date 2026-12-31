#!/bin/sh
# Compilador C++ para Windows desde Linux, envolviendo a Zig.
exec python3 -m ziglang c++ -target x86_64-windows-gnu "$@"

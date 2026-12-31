#!/bin/sh
# Compilador C para Windows desde Linux, envolviendo a Zig.
exec python3 -m ziglang cc -target x86_64-windows-gnu "$@"

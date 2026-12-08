#!/bin/sh
# Copia os cabecalhos do GCC do mingw sem as linhas '#include_next' (o Debian a injeta para puxar a CRT do mingw,
# que nao queremos: o jogo usa os cabecalhos freestanding do decomp). Gera toolchain/include/.
set -eu
D=$(cd "$(dirname "$0")" && pwd)/include; S=$(i686-w64-mingw32-gcc -print-file-name=include)
mkdir -p "$D"
for f in "$S"/*.h; do
  b=$(basename "$f")
  grep -v '^[[:space:]]*#[[:space:]]*include_next' "$f" > "$D/$b"
done

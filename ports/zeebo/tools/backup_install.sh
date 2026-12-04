#!/bin/bash
# Copia de seguranca (so leitura da instalacao) dos arquivos que um build/instalacao pode alterar, com SHA256SUMS.
#
#   tools/backup_install.sh [DESTINO]
#     DESTINO  padrao: ${XDG_CACHE_HOME:-~/.cache}/sa1z-backup/<data-hora>
#     ROOT     env: raiz do fullset (padrao ~/zeebo-roms-fullset)
#
# Guarda, de cada instalacao "Sonic Adventure 1 (...)/mod/199258115": modulo (sa1n.mod/sa1g.mod), .mif, *.ztx,
# sa1_*.pak, udata/ e os *.ovl soltos; e do build: o .mod, os .ztx, os paks de textura e o .build_manifest.
# Nao apaga nem move nada; usa reflink quando o sistema de arquivos permite. Imprime o destino e a contagem.
set -eu
cd "$(dirname "$0")/../../.."
ROOT=${ROOT:-$HOME/zeebo-roms-fullset}
ID=199258115
STAMP=$(date +%Y%m%d-%H%M%S)
DEST=${1:-${XDG_CACHE_HOME:-$HOME/.cache}/sa1z-backup/$STAMP}
[ ! -e "$DEST/SHA256SUMS" ] || { echo "FALHOU: $DEST ja tem um backup (use outro destino)" >&2; exit 1; }
mkdir -p "$DEST"
n=0
copy() { # origem destino-relativo
    [ -f "$1" ] || return 0
    mkdir -p "$DEST/$(dirname "$2")"
    cp --reflink=auto -p "$1" "$DEST/$2"
    n=$((n + 1))
}
for d in "$ROOT"/Sonic\ Adventure\ 1*; do
    [ -d "$d/mod/$ID" ] || continue
    name=$(basename "$d")
    m="$d/mod/$ID"
    for f in "$m"/sa1n.mod "$m"/sa1g.mod "$m"/*.ztx "$m"/sa1_*.pak "$m"/*.ovl "$m"/*.mif "$d/mif/$ID.mif"; do
        [ -f "$f" ] || continue
        copy "$f" "install/$name/${f#"$d"/}"
    done
    if [ -d "$m/udata" ]; then
        for f in "$m"/udata/*; do copy "$f" "install/$name/mod/$ID/udata/$(basename "$f")"; done
    fi
done
for f in build/zeebo/sa1g.mod build/zeebo/ptbr.ztx build/zeebo/en.ztx build/zeebo/es.ztx \
         build/zeebo/sa1_tex_ptbr.pak build/zeebo/sa1_tex_en.pak build/zeebo/.build_manifest; do
    copy "$f" "build/$(basename "$f")"
done
(cd "$DEST" && find . -type f ! -name SHA256SUMS -print0 | sort -z | xargs -0 sha256sum > SHA256SUMS)
echo "backup: $DEST ($n arquivos, $(du -sh "$DEST" | cut -f1)); confira com: (cd '$DEST' && LC_ALL=C sha256sum -c SHA256SUMS | grep -vc ': OK$')  (0 = tudo certo)"

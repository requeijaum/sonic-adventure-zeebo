#!/bin/bash
# Compara o upstream (reshaped/sonic-adventure) com a base do port e separa o que toca codigo que o port compila.
#
#   tools/upstream_check.sh [--add] [--fetch]
#     --add    cria o remoto local `upstream` (https, so leitura; nao mexe em `origin` e nao faz push)
#     --fetch  git fetch upstream main (rede)
#   UPSTREAM_BASE=<commit>  base do port (padrao: tools/upstream.base)
#
# Para cada commit do upstream depois da base imprime: hash, data, titulo e quantos arquivos mudam em
#   jogo   (src/ events/ modules/ sdk/ loader/ config/ include/)  <- candidatos a aplicar no port
#   engine (engine/)                                                <- backends DC/PC do upstream, nao o Zeebo
#   outros (docs, CI, tools/, tests/ ...)
# e os arquivos de `jogo`. Quais ja foram aplicados e por que o resto nao: docs/upstream-sync.md.
set -eu
cd "$(dirname "$0")/../../.."
BASE=${UPSTREAM_BASE:-$(cat ports/zeebo/tools/upstream.base)}
URL=https://github.com/reshaped/sonic-adventure.git
for a in "$@"; do
    case "$a" in
    --add) git remote get-url upstream >/dev/null 2>&1 || git remote add upstream "$URL" ;;
    --fetch) git fetch --quiet upstream main ;;
    *) echo "uso: $0 [--add] [--fetch]" >&2; exit 2 ;;
    esac
done
if ! git rev-parse --verify --quiet upstream/main >/dev/null; then
    echo "sem upstream/main: rode  $0 --add --fetch" >&2
    exit 1
fi
echo "base do port: $BASE ($(git log -1 --format='%ad' --date=short "$BASE"))  upstream/main: $(git rev-parse --short upstream/main)"
n=0
for c in $(git rev-list --reverse "$BASE"..upstream/main); do
    n=$((n + 1))
    files=$(git diff-tree --no-commit-id --name-only -r "$c")
    jogo=$(echo "$files" | grep -E '^(src|events|modules|sdk|loader|config|include)/' || true)
    eng=$(echo "$files" | grep -c '^engine/' || true)
    tot=$(echo "$files" | grep -c . || true)
    nj=$(echo "$jogo" | grep -c . || true)
    printf '%s %s %s\n    arquivos: %s | jogo: %s | engine: %s | outros: %s\n' "$(git log -1 --format='%h' "$c")" \
        "$(git log -1 --format='%ad' --date=short "$c")" "$(git log -1 --format='%s' "$c")" "$tot" "$nj" "$eng" "$((tot - nj - eng))"
    [ -z "$jogo" ] || echo "$jogo" | sed 's/^/      jogo: /'
done
echo "$n commits do upstream depois da base"

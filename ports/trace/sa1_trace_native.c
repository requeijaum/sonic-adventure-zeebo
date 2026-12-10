/* transporte PC do traco SA1TRACE v1 (ports/trace): o jogo nativo escreve as linhas no arquivo de
 * SA1_TRACE_FILE (ou na saida de erro se a variavel faltar). Codigo do host, nao do jogo. */
#include <stdio.h>
#include <stdlib.h>

void sa1_trace_out(const char *line, int len);

void sa1_trace_out(const char *line, int len)
{
    static FILE *out;

    if (!out) {
        const char *path = getenv("SA1_TRACE_FILE");

        out = path ? fopen(path, "w") : stderr;
        if (!out) {
            out = stderr;
        }
    }
    fwrite(line, 1, (size_t)len, out);
    fflush(out);
}

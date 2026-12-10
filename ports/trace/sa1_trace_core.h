/* sa1_trace_core: formato, hash e FNV do traco SA1TRACE v1. Sem dependencia do jogo,
 * do libc e de ponto flutuante: compila igual no SH-4 (GCC), no ARM (Zeebo) e no host.
 * O contrato esta em ports/zeebo/docs/demo-attract/INTERFACES.md. Assume unsigned de 32 bits. */
#ifndef SA1_TRACE_CORE_H
#define SA1_TRACE_CORE_H

/* os campos de simulacao (entram no hash e no diff) e os informativos (f, fs, ex, rt) */
struct trace_rec {
    unsigned seq, smp, on, l, r;
    int x, y;
    unsigned p[3]; /* posicao do jogador 0, bits dos floats */
    unsigned a[3]; /* angulos */
    unsigned v[3]; /* velocidade */
    unsigned md, sm, fl;
    unsigned c[6]; /* camera: posicao e angulos */
    unsigned rn, rs, rl;
    unsigned f, fs, ex, rt;
};

#define TRACE_LINE_MAX 400

/* FNV-1a de 32 bits do passo, encadeado ao hash anterior (0 no passo 0) */
unsigned trace_hash_step(unsigned prev, const struct trace_rec *r);
/* escreve a linha T (com \n); devolve o tamanho, ou -1 se nao couber em cap */
int trace_format_step(char *buf, int cap, const struct trace_rec *r, unsigned h);
/* escreve a linha E */
int trace_format_end(char *buf, int cap, unsigned seq, unsigned smp, unsigned h);
/* FNV-1a de 64 bits de n bytes, so com aritmetica de 32 bits */
void trace_fnv64(const unsigned char *p, unsigned n, unsigned *hi, unsigned *lo);
/* "#chave=valor\n" com valor em texto; devolve o tamanho */
int trace_format_kv(char *buf, int cap, const char *key, const char *val);
/* idem com valor decimal e hexadecimal de 64 bits (hi, lo) */
int trace_format_dec(char *buf, int cap, const char *key, unsigned val);
int trace_format_hex64(char *buf, int cap, const char *key, unsigned hi, unsigned lo);

#endif

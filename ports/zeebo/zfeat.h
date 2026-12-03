/* zfeat.h — Chaves ao vivo do Sub-Menu EFEITOS DE FASE & CPU (T25 / T26).
 *
 * Todos os valores retornam 0 (PADRAO DC) automaticamente quando demo_playing != 0
 * ou event_in_control() != 0, preservando 100% do determinismo de attract demos
 * (hash_ref: IGUAL) e cutscenes. */
#ifndef ZFEAT_H
#define ZFEAT_H

enum {
    ZFEAT_FOOTPRINTS = 0,    /* 0 = ON (DC), 1 = SO PLAYER 1, 2 = OFF */
    ZFEAT_PARTNER_AI = 1,    /* 0 = COMPLETA (DC), 1 = LEVE FORA TELA, 2 = OFF SOLO */
    ZFEAT_FLORA_FAUNA = 2,   /* 0 = ON (DC), 1 = ESTATICO, 2 = OFF */
    ZFEAT_WEATHER = 3,       /* 0 = ON (DC), 1 = METADE, 2 = OFF */
    ZFEAT_CROWDS = 4,        /* 0 = ON (DC), 1 = METADE, 2 = OFF */
    ZFEAT_MIRRORS_WATER = 5, /* 0 = ON (DC), 1 = SIMPLES, 2 = OFF */
    ZFEAT_SHADOWS = 6,       /* 0 = ON (DC), 1 = SO PLAYER, 2 = OFF */
    ZFEAT_FX_GLARE = 7,      /* 0 = ON (DC), 1 = LEVE, 2 = OFF */
    ZFEAT_COUNT = 8
};

int zfeat_mode(int id);
int znpc_skip_world_p2(void);
int znpc_skip_tails_step(void);
extern unsigned int zfeat_frame_seq;

#endif /* ZFEAT_H */

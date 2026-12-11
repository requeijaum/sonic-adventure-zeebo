/* zsys.c — timer e pad do Shinobi sobre o BREW.
 *
 * syTmr*: o jogo mede tempo pelo contador da CPU (1,28 us por conta). Aqui a
 * conta sai de GETUPTIMEMS (1 ms = 781,25 contas), contada desde syTmrInit.
 *
 * pd*: o applet entrega EVT_KEY/EVT_KEY_RELEASE a zsys_key; pdExecPeripheral-
 * Server calcula on/off/press/release por frame, como o servidor do Katana.
 * Só a porta A0 existe (PDD_PORT_A0). Sem analógico: eixos ficam em 0. */

#include <AEEStdLib.h>
#include <AEEVCodes.h>

#include <kamui.h>
#include <shinobi.h>

#include "zstrip.h"
#include "zhid.h"

/* --- timer --- */

static uint32 tmr_base;

void syTmrInit(void)
{
    tmr_base = GETUPTIMEMS();
}

void zlog(const char *what, const char *name, int value);

/* ms de BREW para o perfil do .mod (lá GETUPTIMEMS não existe) */
unsigned int zprof_ms(void)
{
    return GETUPTIMEMS();
}

/* Relogio do profiler ativo: reseta o contador spin_polls do zeebx a cada 32 leituras
 * (SPIN_THRESHOLD = 64) para que medir centenas de tasks num quadro nunca simule espera ociosa. */
unsigned zprof_clock_ms(void)
{
    static unsigned polls;

    if ((++polls & 31u) == 0) {
        (void)STRLEN("");
    }
    return GETUPTIMEMS();
}

Uint32 syTmrGetCount(void)
{
    zlog("poll", "syTmrGetCount", (int)__builtin_return_address(0));
    uint32 ms = GETUPTIMEMS() - tmr_base;

    /* ms * 781.25 = ms * 3125 / 4, sem estourar 32 bits por ~15 min */
    return (ms / 4) * 3125u + (ms % 4) * 781u;
}

Uint32 syTmrDiffCount(Uint32 count1, Uint32 count2)
{
    return count2 - count1;
}

Uint32 syTmrCountToMicro(Uint32 count)
{
    return (count / 25u) * 32u + (count % 25u) * 32u / 25u; /* *1.28 */
}

Uint32 syTmrMicroToCount(Uint32 micro)
{
    return (micro / 32u) * 25u + (micro % 32u) * 25u / 32u; /* /1.28 */
}

/* --- pad --- */

static PDS_PERIPHERAL pad;
static PDS_PERIPHERAL pad2;
static Uint32 held;
/* toque: aperto e solta no mesmo intervalo de leitura ainda contam um quadro */
static Uint32 latched;

int zhid_ativo(void);
int zhid_boomerang(void);

static Uint32 map_hid_buttons(unsigned int b, int is_boom)
{
    Uint32 out = 0;

    if (b & (1u << ZHID_UP))    out |= PDD_DGT_KU;
    if (b & (1u << ZHID_DOWN))  out |= PDD_DGT_KD;
    if (b & (1u << ZHID_LEFT))  out |= PDD_DGT_KL;
    if (b & (1u << ZHID_RIGHT)) out |= PDD_DGT_KR;
    if (b & ((1u << ZHID_START) | (1u << ZHID_BACK))) out |= PDD_DGT_ST;
    if (is_boom) {
        if (b & (1u << ZHID_B1)) out |= PDD_DGT_TA;
        if (b & (1u << ZHID_B2)) out |= PDD_DGT_TB;
        if (b & (1u << ZHID_B3)) out |= PDD_DGT_TX;
        if (b & (1u << ZHID_B4)) out |= PDD_DGT_TY;
    } else {
        if (b & (1u << ZHID_B1)) out |= PDD_DGT_TA;
        if (b & (1u << ZHID_B4)) out |= PDD_DGT_TB;
        if (b & (1u << ZHID_B3)) out |= PDD_DGT_TY;
        if (b & (1u << ZHID_B2)) out |= PDD_DGT_TX;
    }
    if (b & (1u << ZHID_ZL))    out |= PDD_DGT_TL;
    if (b & (1u << ZHID_ZR))    out |= PDD_DGT_TR;
    return out;
}

void zsys_right_stick(int *rx, int *ry)
{
    if (zmenu_is_open()) {
        *rx = 0;
        *ry = 0;
        return;
    }
    *rx = (int)pad.x2;
    *ry = (int)pad.y2;
}

static Uint32 key_bit(uint16 key)
{
    switch (key) {
    case AVK_UP:     return PDD_DGT_KU;
    case AVK_DOWN:   return PDD_DGT_KD;
    case AVK_LEFT:   return PDD_DGT_KL;
    case AVK_RIGHT:  return PDD_DGT_KR;
    case AVK_SELECT: return PDD_DGT_TA;
    /* o controle do Zeebo (e o zeebx: Z/Enter) manda o botão 1 como
     * AVK_CONFIRM (0xe064): vale só o A. O Start vem do HOME/Start */
    case 0xe064:     return PDD_DGT_TA;
    case AVK_CLR:    return PDD_DGT_TB;
    case AVK_SOFT1:  return PDD_DGT_ST;
    case AVK_SOFT2:  return PDD_DGT_TX;
    case AVK_SEND:   return PDD_DGT_TY;
    default:         return 0;
    }
}

void zsys_key(int down, uint16 key)
{
    Uint32 bit = key_bit(key);

    if (down && key == AVK_POUND) {
        zhud_toggle();
        return;
    }
    if (down && key == AVK_STAR) {
        zmenu_toggle();
        return;
    }
    if (down) {
        zlog("pad", bit != 0 ? "tecla" : "tecla sem botao", key);
    }

    if (down) {
        held |= bit;
        latched |= bit;
    } else {
        held &= ~bit;
    }
}

void pdInitPeripheral(Sint32 logic, void *recvbuf, void *sendbuf)
{
    (void)logic;
    (void)recvbuf;
    (void)sendbuf;
    held = 0;
    latched = 0;
    pad.id = PDD_DEV_CONTROLLER;
    /* o jogo só lê a porta se o suporte disser controle (src/system/pad.c) */
    pad.support = PDD_DEV_CONTROLLER;
    pad.old = 0;
    pad.on = pad.off = pad.press = pad.release = 0;
    MEMSET(&pad2, 0, sizeof(pad2));
    pad2.off = ~0u;
}

/* Menu de debug escondido: L + R + Cima segurados por 3 s reiniciam o jogo (o reset do
 * console, zgame_reset) direto no menu de fases do titulo (src/main.c e title.c). Precisa
 * do controle IHID: L e R so existem la. */
#define ZDEBUG_HOLD_MS 3000u
#define ZDEBUG_COMBO (PDD_DGT_TL | PDD_DGT_TR | PDD_DGT_KU)

int zdebug_menu_pending;
static int zdebug_stage_active;

int zdebug_menu_take(void)
{
    int was = zdebug_menu_pending;

    zdebug_menu_pending = 0;
    return was;
}

void zdebug_stage_set_active(int on)
{
    zdebug_stage_active = on ? 1 : 0;
}

int zdebug_stage_is_active(void)
{
    return zdebug_stage_active;
}

static void zdebug_menu_watch(Uint32 now)
{
    static int holding;
    static Uint32 since;
    extern int game_mode __attribute__((weak));
    void zgame_reset(void) __attribute__((weak));

    if ((now & ZDEBUG_COMBO) != ZDEBUG_COMBO) {
        holding = 0;
        return;
    }
    if (!holding) {
        holding = 1;
        since = syTmrGetCount();
        return;
    }
    /* syTmrGetCount: 781,25 contas por ms.
     * Em qualquer modo ativo (game_mode != 0), seta apenas zdebug_menu_pending = 1
     * para o proprio laco do jogo executar stage_stop/stage_unload/OVERLAY_RESET na
     * corrotina principal sem vazar land->users/heap/tasks nem corromper pilhas. */
    if (holding == 1 && syTmrGetCount() - since >= ZDEBUG_HOLD_MS * 781u) {
        holding = 2; /* aguarda soltar o combo para nao disparar duas vezes */
        zdebug_menu_pending = 1;
        zlog("debug", "menu de debug: L+R+Cima por 3 s", &game_mode != 0 ? game_mode : -1);
        if ((&game_mode == 0 || game_mode == 0) && zgame_reset != 0) {
            zgame_reset();
        }
    }
}

/* Menu in-game de configuracao do port: L + R + Baixo segurados por 3 s abrem/fecham
 * o menu ao vivo sem resetar o jogo (salva em udata/<nome>.cfg ao fechar).
 * Atalho do Profiler HUD no gamepad: L + R + Esquerda por 1 s (ou '#' no teclado). */
#define ZMENU_HOLD_MS 3000u
#define ZMENU_COMBO (PDD_DGT_TL | PDD_DGT_TR | PDD_DGT_KD)

static void zport_menu_watch(Uint32 now)
{
    static int state;
    static Uint32 since;

    if ((now & ZMENU_COMBO) != ZMENU_COMBO) {
        state = 0;
        return;
    }
    if (state == 0) {
        state = 1;
        since = syTmrGetCount();
        return;
    }
    if (state == 1 && syTmrGetCount() - since >= ZMENU_HOLD_MS * 781u) {
        state = 2;
        zlog("menu", "menu do port: L+R+Baixo por 3 s", 1);
        zmenu_toggle();
    }
}

#define ZPROFHUD_HOLD_MS 1000u
#define ZPROFHUD_COMBO (PDD_DGT_TL | PDD_DGT_TR | PDD_DGT_KL)

static void zprof_hud_watch(Uint32 now)
{
    static int state;
    static Uint32 since;

    if ((now & ZPROFHUD_COMBO) != ZPROFHUD_COMBO) {
        state = 0;
        return;
    }
    if (state == 0) {
        state = 1;
        since = syTmrGetCount();
        return;
    }
    if (state == 1 && syTmrGetCount() - since >= ZPROFHUD_HOLD_MS * 781u) {
        state = 2;
        zhud_toggle();
    }
}

void pdExecPeripheralServer(void)
{
    static Uint32 raw_old;
    static int swallow_until_clear;
    Uint32 now = held | latched;
    int lx = 0, ly = 0, rx = 0, ry = 0;

    latched = 0;
    {
        unsigned int b = zhid_poll(&lx, &ly, &rx, &ry);

        now |= map_hid_buttons(b, zhid_boomerang());
        pad.x1 = (Sint16)lx;
        pad.y1 = (Sint16)ly;
        pad.x2 = (Sint16)rx;
        pad.y2 = (Sint16)ry;
        pad.l = (b & (1u << ZHID_ZL)) ? 255 : 0;
        pad.r = (b & (1u << ZHID_ZR)) ? 255 : 0;
    }
    /* Porta B0 (Co-op 2 Jogadores com Tails): sondagem automatica do 2o controle USB/HID */
    {
        int lx2 = 0, ly2 = 0, rx2 = 0, ry2 = 0;
        unsigned int b2 = zhid_poll_port(1, &lx2, &ly2, &rx2, &ry2);

        if (zhid_ativo_port(1)) {
            Uint32 now2 = zmenu_is_open() ? 0u : map_hid_buttons(b2, zhid_boomerang_port(1));

            pad2.id = PDD_DEV_CONTROLLER;
            pad2.support = PDD_DEV_CONTROLLER;
            pad2.x1 = zmenu_is_open() ? 0 : (Sint16)lx2;
            pad2.y1 = zmenu_is_open() ? 0 : (Sint16)ly2;
            pad2.x2 = zmenu_is_open() ? 0 : (Sint16)rx2;
            pad2.y2 = zmenu_is_open() ? 0 : (Sint16)ry2;
            pad2.l = (!zmenu_is_open() && (b2 & (1u << ZHID_ZL))) ? 255 : 0;
            pad2.r = (!zmenu_is_open() && (b2 & (1u << ZHID_ZR))) ? 255 : 0;
            pad2.press = now2 & ~pad2.old;
            pad2.release = pad2.old & ~now2;
            pad2.on = now2;
            pad2.off = ~now2;
            pad2.old = now2;
        } else {
            pad2.id = 0;
            pad2.support = 0;
            pad2.press = pad2.release = pad2.on = pad2.old = 0;
            pad2.off = ~0u;
            pad2.x1 = pad2.y1 = pad2.x2 = pad2.y2 = 0;
            pad2.l = pad2.r = 0;
        }
    }
    zdebug_menu_watch(now);
    zport_menu_watch(now);
    zprof_hud_watch(now);
    zaudio_bgm_heartbeat();
    {
        extern int game_mode __attribute__((weak));
        extern int demo_playing __attribute__((weak));

        if ((&demo_playing != 0 && demo_playing != 0) ||
            (&game_mode != 0 && (game_mode == 1 || game_mode == 8 ||
                                 game_mode == 10 || game_mode == 11 || game_mode == 15))) {
            zdebug_stage_active = 0;
        }
    }
    {
        static int lr_dpad_latched;
        Uint32 raw_press = now & ~raw_old;
        int was_open = zmenu_is_open();

        raw_old = now;
        if (was_open) {
            zmenu_input(raw_press, now, lx, ly);
            if (!zmenu_is_open()) {
                swallow_until_clear = 1; /* engole o botao que fechou o menu ate soltar */
                lr_dpad_latched = 0;
            }
            now = 0;
            pad.x1 = pad.y1 = pad.x2 = pad.y2 = 0;
            pad.l = pad.r = 0;
        } else if (swallow_until_clear) {
            if (now == 0) {
                swallow_until_clear = 0;
                lr_dpad_latched = 0;
            } else {
                now = 0;
                pad.x1 = pad.y1 = pad.x2 = pad.y2 = 0;
                pad.l = pad.r = 0;
            }
        } else {
            const Uint32 lr_mask = PDD_DGT_TL | PDD_DGT_TR;
            const Uint32 dpad_mask = PDD_DGT_KU | PDD_DGT_KD | PDD_DGT_KL | PDD_DGT_KR;
            int both_lr = ((now & lr_mask) == lr_mask);

            if (both_lr && (now & dpad_mask)) {
                lr_dpad_latched = 1;
            } else if ((now & (lr_mask | dpad_mask)) == 0) {
                lr_dpad_latched = 0;
            }
            if (both_lr || lr_dpad_latched) {
                /* Segurando L+R (ou soltando um combo de debug/menu L+R+D-pad): trava a
                 * camera no D-pad (SURVEY), no analogico direito 360 (x2/y2) e nos gatilhos. */
                now &= ~(lr_mask | dpad_mask);
                pad.x2 = 0;
                pad.y2 = 0;
                pad.l = 0;
                pad.r = 0;
            }
        }
    }
    pad.id = PDD_DEV_CONTROLLER;
    /* o Dreamcast reporta botão pressionado como bit 0 em `on`/1 em `off`?
     * Não: `on` é o mask dos pressionados (ver comentário em shinobi.h) */
    pad.press = now & ~pad.old;
    pad.release = pad.old & ~now;
    pad.on = now;
    pad.off = ~now;
    pad.old = now;
}

const PDS_PERIPHERAL *pdGetPeripheral(Uint32 port)
{
    zlog("poll", "pdGetPeripheral", (int)__builtin_return_address(0));
    /* como no DC, toda porta tem um registro; as sem controle ficam zeradas
     * (o campo escreve per_info[1]->press sem olhar) */
    static PDS_PERIPHERAL empty[3];

    if (port == PDD_PORT_A0) {
        return &pad;
    }
    if (port == PDD_PORT_B0) return zhid_ativo_port(1) ? &pad2 : &empty[0];
    if (port == PDD_PORT_C0) return &empty[1];
    if (port == PDD_PORT_D0) return &empty[2];
    return 0;
}

const NJS_PERIPHERAL *njGetPeripheral(Uint32 port)
{
    return pdGetPeripheral(port);
}

/* --- ponte para a cena de teste --- */

static int pad_x, pad_y;
static Uint32 t_first, t_last;
static int t_frames, t_bad;

void zsys_frame(void)
{
    Uint32 now = syTmrGetCount();

    pdExecPeripheralServer();
    if (pad.on & PDD_DGT_KL) pad_x -= 4;
    if (pad.on & PDD_DGT_KR) pad_x += 4;
    if (pad.on & PDD_DGT_KU) pad_y -= 4;
    if (pad.on & PDD_DGT_KD) pad_y += 4;
    if (t_frames == 0) {
        t_first = now;
    } else if (now < t_last) {
        t_bad = 1; /* o contador voltou */
    }
    t_last = now;
    t_frames++;
}

int zsys_pad_x(void) { return pad_x; }
int zsys_pad_y(void) { return pad_y; }

/* 1 se o contador subiu ~1,28 us por conta (entre 12 e 60 ms/frame: 60 a ~17 fps) */
int zsys_timer_ok(void)
{
    Uint32 micro;

    if (t_bad) {
        return 0;
    }
    if (t_frames < 10) {
        return 1; /* ainda sem amostra: não acusa */
    }
    micro = syTmrCountToMicro(t_last - t_first);
    micro /= (Uint32)(t_frames - 1);
    return micro >= 12000u && micro <= 60000u;
}

/* --- TMU do SH-4, contador 1 (src/system/timer.c) -------------------------
 * O jogo escreve TCNT1 = 12.500.000 e lê a contagem regressiva a 12,5 MHz
 * para medir o frame. Aqui a escrita marca o instante e a leitura devolve o
 * valor escrito menos o tempo passado (syTmrGetCount: 781,25 contas por ms;
 * 12.500 tiques do TMU por ms). */
Uint8 ztmu_tstr;
Uint32 ztmu_tcor1;
Uint16 ztmu_tcr1;
static Uint32 tcnt1_value;
static Uint32 tcnt1_written;
static Uint32 tcnt1_at;

Uint32 *ztmu_tcnt1_ref(void)
{
    extern int demo_playing __attribute__((weak));
    Uint32 now = syTmrGetCount();

    /* demo de gravacao: o PC nativo le o TCNT1 como memoria que so recebe escrita (nenhum tempo passa),
     * entao stage_run_action nunca ganha o passo extra de timer_elapsed() >= limite. No Zeebo o tempo
     * real passa e um quadro lento ganha esse passo, o que muda a fase de frame_step e o rand da demo.
     * Na demo o contador fica no valor escrito, como no PC. */
    if (&demo_playing != 0 && demo_playing != 0) {
        tcnt1_written = tcnt1_value;
        tcnt1_at = now;
        return &tcnt1_value;
    }
    if (tcnt1_value != tcnt1_written) { /* o jogo escreveu desde a última leitura */
        tcnt1_written = tcnt1_value;
        tcnt1_at = now;
    } else {
        /* contas do syTmr (1,28 us) para tiques do TMU (0,08 us): x16 */
        Uint32 ticks = (now - tcnt1_at) * 16u;

        tcnt1_value = ticks < tcnt1_written ? tcnt1_written - ticks : 0;
        tcnt1_written = tcnt1_value;
        tcnt1_at = now;
    }
    return &tcnt1_value;
}

/* --- relogio (RTC) --- */

/* o Zeebo da a hora pelo BREW (GETTIMESECONDS, segundos desde 6/1/1980). Sem
 * isto o stub gerado devolvia sem preencher a data e o jogo lia lixo da pilha:
 * o id dos Chao (chao.c) e a data dos saves (card.c) saiam errados. Se o RTC
 * voltou a 1980 (aparelho sem pilha), a data e essa mesma: o jogo so precisa
 * de valores validos e que mudem com o tempo. */
Sint32 syRtcInit(void)
{
    return 0;
}

void syRtcFinish(void)
{
}

Sint32 syRtcGetDate(SYS_RTC_DATE *date)
{
    JulianType j;

    if (date == 0) {
        return -1;
    }
    GETJULIANDATE((uint32)GETTIMESECONDS(), &j);
    date->year = (Uint16)j.wYear;
    date->month = (Uint8)j.wMonth;
    date->day = (Uint8)j.wDay;
    date->hour = (Uint8)j.wHour;
    date->minute = (Uint8)j.wMinute;
    date->second = (Uint8)j.wSecond;
    date->dayofweek = (Uint8)((j.wWeekDay + 1) % 7); /* BREW: 0 = segunda */
    date->ageofmoon = 0;
    return 0;
}

/* controle do Zeebo pelo IHID: os 16 botoes, os 2 analogicos e suporte Co-op 2P (Tails).
 * EVT_KEY so entrega a cruz, o 1 e poucos botoes; o SA1 anda pelo analogico
 * e usa os gatilhos para a camera. Sem IHID (ou sem controle ligado) tudo
 * volta ao que o EVT_KEY ja da. Com 2 controles conectados (h[0] e h[1]),
 * a porta B0 do Shinobi acorda automaticamente para o Jogador 2 controlar o Tails. */
#include <AEEStdLib.h>
#include <AEEShell.h>
#include <AEEClassIDs.h>
#include "AEEHID.bid"
#include "AEEIHID.h"
#include "AEEIHIDDevice.h"
#include "AEEHIDDevice_Joystick.h"

#include "zhid.h"

void zlog(const char *what, const char *name, int value);

#define NAXES 4 /* LX, LY, RX, RY */
#define ZHID_SLOTS 2

struct zhid_slot {
    IHIDDevice *dev;
    int handle;
    int is_boom;
    zboom_t boom;
    unsigned int btn_state;
    int axis_field[NAXES];
    int axis_min[6];
    int axis_max[6];
    int failures;
};

static IHID *hid;
static struct zhid_slot slots[ZHID_SLOTS];
static int retry_p1;
static int retry_p2 = 120;

static int field_of(const AEEHIDPositionInfo *p, int i)
{
    switch (i) {
    case 0: return p->nX;
    case 1: return p->nY;
    case 2: return p->nZ;
    case 3: return p->nRx;
    case 4: return p->nRy;
    default: return p->nRz;
    }
}

static int bit_of(int uid)
{
    switch ((unsigned int)uid) {
    case AEEUID_HIDJoystick_DPad_Up:              return ZHID_UP;
    case AEEUID_HIDJoystick_DPad_Down:            return ZHID_DOWN;
    case AEEUID_HIDJoystick_DPad_Left:            return ZHID_LEFT;
    case AEEUID_HIDJoystick_DPad_Right:           return ZHID_RIGHT;
    case AEEUID_HIDJoystick_Start:                return ZHID_START;
    case AEEUID_HIDJoystick_Back:                 return ZHID_BACK;
    /* o Z-Pad numera ao contrario do cabecalho do BREW: o botao 1 impresso (o de baixo) chega
     * com o UID que o AEEHIDDevice_Joystick.h chama de Button_2, e o 2 com o de Button_1
     * (medido no aparelho pelo zeebx-emu, src/input/mod.rs). */
    case AEEUID_HIDJoystick_Button_1:             return ZHID_B2;
    case AEEUID_HIDJoystick_Button_2:             return ZHID_B1;
    case AEEUID_HIDJoystick_Button_3:             return ZHID_B3;
    case AEEUID_HIDJoystick_Button_4:             return ZHID_B4;
    case AEEUID_HIDJoystick_Left_Shoulder_Upper:  return ZHID_ZL;
    case AEEUID_HIDJoystick_Left_Shoulder_Lower:  return ZHID_L2;
    case AEEUID_HIDJoystick_Right_Shoulder_Upper: return ZHID_ZR;
    case AEEUID_HIDJoystick_Right_Shoulder_Lower: return ZHID_R2;
    default:                                      return -1;
    }
}

static void init_slot_axes(struct zhid_slot *s)
{
    AEEHIDPositionInfo ax, lo, hi;
    AEEHIDDeviceInfo info;
    static const int want[NAXES] = {
        AEEUID_HIDJoystick_LeftThumb_X,
        AEEUID_HIDJoystick_LeftThumb_Y,
        AEEUID_HIDJoystick_RightThumb_X,
        AEEUID_HIDJoystick_RightThumb_Y
    };
    int i, f;

    for (i = 0; i < NAXES; i++) {
        s->axis_field[i] = -1;
    }
    MEMSET(&info, 0, sizeof(info));
    s->is_boom = IHIDDevice_GetDeviceInfo(s->dev, &info) == SUCCESS &&
                 info.wVendorID == ZBOOM_VENDOR &&
                 info.wProductID == ZBOOM_PRODUCT;
    zboom_reset(&s->boom);
    s->btn_state = 0;
    s->failures = 0;

    MEMSET(&ax, 0, sizeof(ax));
    MEMSET(&lo, 0, sizeof(lo));
    MEMSET(&hi, 0, sizeof(hi));
    IHIDDevice_GetAxesInfo(s->dev, &ax);
    IHIDDevice_GetMinPositionInfo(s->dev, &lo);
    IHIDDevice_GetMaxPositionInfo(s->dev, &hi);
    for (f = 0; f < 6; f++) {
        s->axis_min[f] = field_of(&lo, f);
        s->axis_max[f] = field_of(&hi, f);
        for (i = 0; i < NAXES; i++) {
            if (field_of(&ax, f) == want[i]) {
                s->axis_field[i] = f;
            }
        }
    }
}

static int open_devices(void)
{
    int n = 0;
    int h[4];
    int k, opened = 0;

    if (!hid || IHID_GetConnectedDevices(hid, AEEUID_HID_Joystick_Device, h, 4, &n) != SUCCESS || n < 1) {
        return 0;
    }
    for (k = 0; k < n && k < 4; k++) {
        int target = -1;

        if (slots[0].dev && slots[0].handle == h[k]) {
            continue;
        }
        if (slots[1].dev && slots[1].handle == h[k]) {
            continue;
        }
        if (!slots[0].dev) {
            target = 0;
        } else if (!slots[1].dev) {
            target = 1;
        } else {
            break;
        }
        if (IHID_CreateDevice(hid, h[k], &slots[target].dev) == SUCCESS && slots[target].dev != 0) {
            slots[target].handle = h[k];
            init_slot_axes(&slots[target]);
            if (target == 0) {
                zlog("hid", slots[0].is_boom ? "Boomerang P1 aberto" : "controle P1 aberto", h[k]);
            } else {
                zlog("hid", slots[1].is_boom ? "Boomerang P2 aberto (Tails)" : "controle P2 aberto (Tails)", h[k]);
            }
            opened++;
        } else {
            slots[target].dev = 0;
        }
    }
    return opened > 0 || slots[0].dev != 0;
}

void zhid_open(IShell *shell)
{
    int s, i;

    if (hid || !shell) {
        return;
    }
    for (s = 0; s < ZHID_SLOTS; s++) {
        for (i = 0; i < NAXES; i++) {
            slots[s].axis_field[i] = -1;
        }
    }
    if (ISHELL_CreateInstance(shell, AEECLSID_HID, (void **)&hid) != SUCCESS) {
        hid = 0;
        zlog("hid", "sem IHID", 0);
        return;
    }
    if (!open_devices()) {
        zlog("hid", "sem controle", 0);
    }
}

int zhid_ativo_port(int idx)
{
    return (idx >= 0 && idx < ZHID_SLOTS && slots[idx].dev != 0) ? 1 : 0;
}

int zhid_ativo(void)
{
    return zhid_ativo_port(0);
}

int zhid_boomerang_port(int idx)
{
    return (idx >= 0 && idx < ZHID_SLOTS && slots[idx].dev != 0 && slots[idx].is_boom) ? 1 : 0;
}

int zhid_boomerang(void)
{
    return zhid_boomerang_port(0);
}

static void release_slot(struct zhid_slot *s)
{
    if (s->dev) {
        IHIDDevice_Release(s->dev);
        s->dev = 0;
    }
    s->handle = 0;
    s->btn_state = 0;
    s->is_boom = 0;
    s->failures = 0;
}

void zhid_close(void)
{
    int s;

    for (s = 0; s < ZHID_SLOTS; s++) {
        release_slot(&slots[s]);
    }
    if (hid) {
        IHID_Release(hid);
        hid = 0;
    }
    retry_p1 = 0;
    retry_p2 = 120;
}

/* contadores da entrada (P1): o relatorio da janela so imprime o que mudou */
static int in_polls, in_polls_axis, in_btn_changes;
static int in_last_lx, in_last_ly, in_last_rx, in_last_ry, in_axis_seen;
static unsigned in_last_btn;

static int norm_slot(const struct zhid_slot *s, int axis, const AEEHIDPositionInfo *p)
{
    int f = s->axis_field[axis];
    int span, v;

    if (f < 0) {
        return 0;
    }
    span = s->axis_max[f] - s->axis_min[f];
    if (span <= 0) {
        return 0;
    }
    v = (int)(((long long)(field_of(p, f) - s->axis_min[f]) * 255) / span) - 128;
    if (v < -128) {
        v = -128;
    }
    if (v > 127) {
        v = 127;
    }
    return v;
}

/* Condicionamento radial 2D para analogicos circulares modernos (DS4, DualSense, Xbox, Z-Pad):
 * 1) Deadzone radial pequena (r < 10) sem degrau axial (src/system/pad.c ja subtrai PAD_DEAD_ZONE=12);
 * 2) Ganho radial de circulo -> gate do Dreamcast (~1.18x = 302/256, clampado em [-128, +127]),
 *    garantindo stroke >= 1.0 nas diagonais de 45 graus para nao cortar a aceleracao em rampas. */
static void condition_stick(int *px, int *py)
{
    int x = *px, y = *py;
    int r2 = x * x + y * y;

    if (r2 < 100) {
        *px = 0;
        *py = 0;
        return;
    }
    x = (x * 302) >> 8;
    y = (y * 302) >> 8;
    if (x < -128) x = -128;
    if (x > 127)  x = 127;
    if (y < -128) y = -128;
    if (y > 127)  y = 127;
    *px = x;
    *py = y;
}

#define ZHID_EVENTS 64
#define ZHID_FALHAS 120

unsigned int zhid_poll_port(int idx, int *lx, int *ly, int *rx, int *ry)
{
    struct zhid_slot *s;
    AEEHIDButtonInfo b;
    AEEHIDPositionInfo p;
    uint32 ts = 0;
    boolean lost = FALSE;
    int events;

    *lx = *ly = *rx = *ry = 0;
    if (idx < 0 || idx >= ZHID_SLOTS) {
        return 0;
    }
    s = &slots[idx];
    if (!s->dev) {
        if (hid) {
            if (idx == 0 && --retry_p1 <= 0) {
                retry_p1 = 60;
                open_devices();
            } else if (idx == 1 && --retry_p2 <= 0) {
                retry_p2 = 120;
                open_devices();
            }
        }
        if (!s->dev) {
            return 0;
        }
    }
    if (s->is_boom) {
        MEMSET(&p, 0, sizeof(p));
        if (IHIDDevice_GetPositionState(s->dev, &p) != SUCCESS) {
            if (++s->failures >= ZHID_FALHAS) {
                zlog("hid", "controle sumiu", idx + 1);
                release_slot(s);
                if (idx == 0) retry_p1 = 1;
                else retry_p2 = 30;
            }
            return 0;
        }
        s->failures = 0;
        return zboom_update(&s->boom, (const unsigned int *)(void *)&p, lx, ly);
    }
    for (events = 0; events < ZHID_EVENTS &&
         IHIDDevice_GetNextButtonEvent(s->dev, &b, &ts, &lost) == SUCCESS; events++) {
        int bit = bit_of(b.nButtonUID);

        if (bit >= 0) {
            if (b.nState) {
                s->btn_state |= 1u << bit;
            } else {
                s->btn_state &= ~(1u << bit);
            }
        }
    }
    MEMSET(&p, 0, sizeof(p));
    if (IHIDDevice_GetPositionState(s->dev, &p) != SUCCESS) {
        if (++s->failures >= ZHID_FALHAS) {
            zlog("hid", "controle sumiu", idx + 1);
            release_slot(s);
            if (idx == 0) retry_p1 = 1;
            else retry_p2 = 30;
            return 0;
        }
    } else {
        s->failures = 0;
        *lx = norm_slot(s, 0, &p);
        *ly = norm_slot(s, 1, &p);
        *rx = norm_slot(s, 2, &p);
        *ry = norm_slot(s, 3, &p);
        condition_stick(lx, ly);
        condition_stick(rx, ry);
        if (idx == 0) {
            in_polls++;
            if ((*lx | *ly | *rx | *ry) != 0) {
                in_polls_axis++;
                in_last_lx = *lx; in_last_ly = *ly; in_last_rx = *rx; in_last_ry = *ry;
            }
        }
    }
    if (idx == 0 && s->btn_state != in_last_btn) {
        in_btn_changes++;
        in_last_btn = s->btn_state;
    }
    return s->btn_state;
}

unsigned int zhid_poll(int *lx, int *ly, int *rx, int *ry)
{
    return zhid_poll_port(0, lx, ly, rx, ry);
}

extern void zlogd(const char *what, const char *name, int value);
extern struct { int ang; unsigned stroke; } pad_sticks[] __attribute__((weak));

void zhid_report(void)
{
    static int prev[9];
    static unsigned windows;
    int now[9], i;
    static const char *const names[9] = {
        "eixo ativo (0/1)", "mudancas de botao", "botoes (mascara)", "ultimo lx", "ultimo ly",
        "ultimo rx", "ultimo ry", "jogo: stroke x1000", "jogo: angulo (0..65535)"};
    union {
        unsigned u;
        float f;
    } s;

    if ((windows++ & 7) == 0) {
        zlogd("tin", "leituras do controle (total)", in_polls);
        zlogd("tin", "leituras com eixo (total)", in_polls_axis);
    }
    s.u = pad_sticks != 0 ? pad_sticks[0].stroke : 0;
    now[0] = (in_last_lx | in_last_ly | in_last_rx | in_last_ry) != 0 &&
             in_polls_axis != 0 && in_polls_axis != in_axis_seen;
    in_axis_seen = in_polls_axis;
    now[1] = in_btn_changes; now[2] = (int)in_last_btn;
    now[3] = in_last_lx; now[4] = in_last_ly; now[5] = in_last_rx; now[6] = in_last_ry;
    now[7] = (int)(s.f * 1000.0f);
    now[8] = pad_sticks != 0 ? pad_sticks[0].ang : 0;
    for (i = 0; i < 9; i++) {
        if (now[i] != prev[i]) {
            zlogd("tin", names[i], now[i]);
        }
        prev[i] = now[i];
    }
}

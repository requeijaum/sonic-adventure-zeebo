/* libm.c — o que o decomp usa de math double (ADX_GetCoefficient usa
 * sqrt/cos). No ARM sem FPU, converte para as versões float do softfloat. */
float sqrtf(float x);
float cosf(float x);
extern float _in_acoss(float x) __attribute__((weak));
extern float _in_asins(float x) __attribute__((weak));

/* Clampa entradas fora de [-1, +1] (ex.: 1.00000012f vindo de zmath_rsqrtf_fast em normais
 * alinhadas aos eixos de tetos, paredes e rampas): no SH-4 FTRC(NaN) devolvia 0x80000000 (180 graus
 * em 16 bits), enquanto no ARM EABI __aeabi_f2iz(NaN) devolve 0 (invertendo tetos e zerando paredes). */
float acosf(float x)
{
    if (x != x || x >= 1.0f) {
        return 0.0f;
    }
    if (x <= -1.0f) {
        return 3.14159265358979323846f;
    }
    return _in_acoss ? _in_acoss(x) : 0.0f;
}

float asinf(float x)
{
    if (x != x) {
        return 0.0f;
    }
    if (x >= 1.0f) {
        return 1.57079632679489661923f;
    }
    if (x <= -1.0f) {
        return -1.57079632679489661923f;
    }
    return _in_asins ? _in_asins(x) : 0.0f;
}

double sqrt(double x)
{
    return (double)sqrtf((float)x);
}

double cos(double x)
{
    return (double)cosf((float)x);
}

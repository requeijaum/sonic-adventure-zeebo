#include <stdlib.h>

extern unsigned long _rnext;

#ifdef SA1_TRACE
/* ports/trace: counts the calls, the last value and the call site, and changes nothing else */
unsigned trace_rand_calls;
unsigned trace_srand_calls;
unsigned trace_rand_last;
unsigned trace_rand_site;
extern void trace_probe(const char *tag, int n, const unsigned *w);
#endif

int rand(void)
{
#ifdef SA1_TRACE
    int value;

    _rnext = (_rnext * 1103515245) + 12345;
    value = (_rnext >> 16) & RAND_MAX;
    trace_rand_calls++;
    trace_rand_last = (unsigned)value;
    trace_rand_site = (unsigned)__builtin_return_address(0);
    {
        unsigned w[3];

        w[0] = trace_rand_calls;
        w[1] = (unsigned)value;
        w[2] = trace_rand_site;
        trace_probe("rd", 3, w);
    }
    return value;
#else
    _rnext = (_rnext * 1103515245) + 12345;
    return (_rnext >> 16) & RAND_MAX;
#endif
}

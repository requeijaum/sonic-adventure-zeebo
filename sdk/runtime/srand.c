#include <stdlib.h>

extern unsigned long _rnext;

#ifdef SA1_TRACE
extern unsigned trace_srand_calls;
extern unsigned trace_rand_calls;
#endif

void srand(unsigned int seed)
{
    _rnext = seed;
#ifdef SA1_TRACE
    trace_srand_calls++;
    /* rn counts the calls since the last srand: a recorded demo starts from srand(0) */
    trace_rand_calls = 0;
#endif
}

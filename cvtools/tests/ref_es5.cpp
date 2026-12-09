// Reference wrapper: Expert Sleepers' original es5encoder~ source, unmodified.
#include "reference/es5encoder_tilde.cpp"

// Run es5encoder~'s perform routine on n frames of 6 header inputs.
void refEs5(const float *const in[6], float *outL, float *outR, long n)
{
    t_int w[11];
    w[1] = 0;
    for (int i = 0; i < 6; ++i)
        w[2 + i] = t_int(in[i]);
    w[8] = t_int(outL);
    w[9] = t_int(outR);
    w[10] = t_int(n);
    es5encoder_perform(w);
}

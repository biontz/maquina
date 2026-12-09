// Reference wrapper: Expert Sleepers' original esx8cvencoder~ source, unmodified.
#include "reference/esx8cvencoder_tilde.cpp"

struct RefEsx8Cv {
    t_esx8cvencoder x{};
};

RefEsx8Cv *refEsx8CvNew()
{
    auto *r = new RefEsx8Cv;
    r->x.m_phase = 0;
    r->x.m_value = 0;
    return r;
}

void refEsx8CvFree(RefEsx8Cv *r) { delete r; }

// Run esx8cvencoder~'s perform routine on one block (state kept between blocks).
void refEsx8Cv(RefEsx8Cv *r, const float *const in[8], float *out, long n)
{
    t_int w[12];
    w[1] = t_int(&r->x);
    for (int i = 0; i < 8; ++i)
        w[2 + i] = t_int(in[i]);
    w[10] = t_int(out);
    w[11] = t_int(n);
    esx8cvencoder_perform(w);
}

    float rise[together], p[together], r[together];
    Wide a[together][groups], b[together][groups], band[together][groups], low[together][groups];
    for (int s = 0; s < together; ++s)
    {
        rise[s] = c[s].g;
        p[s] = 1 / (1 + rise[s] * (rise[s] + c[s].k));
        r[s] = rise[s] * p[s];
        std::memcpy (a[s], c[s].s1, sizeof a[s]);
        std::memcpy (b[s], c[s].s2, sizeof b[s]);
        std::memcpy (band[s], c[s].band, sizeof band[s]);
        std::memcpy (low[s], c[s].low, sizeof low[s]);
    }
    for (int n = 0; n < count; ++n, in += 8 * groups, out += 8 * groups)
        for (int i = 0; i < groups; ++i)
        {
            Wide x, y;
            std::memcpy (&x, in + 8 * i, sizeof x);
            std::memcpy (&y, out + 8 * i, sizeof y);
            for (int s = 0; s < together; ++s)
            {
                const Wide v = p[s] * a[s][i] + r[s] * (x - b[s][i]), up = rise[s] * v, w = b[s][i] + up;
                a[s][i] = v + v - a[s][i];
                b[s][i] = w + up;
                y = y + band[s][i] * v + low[s][i] * w;
            }
            std::memcpy (out + 8 * i, &y, sizeof y);
        }
    for (int s = 0; s < together; ++s)
    {
        std::memcpy (c[s].s1, a[s], sizeof a[s]);
        std::memcpy (c[s].s2, b[s], sizeof b[s]);
    }

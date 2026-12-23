    const float rise = c.g, p = 1 / (1 + rise * (rise + c.k)), r = rise * p;
    Wide a[groups], b[groups], band[groups], low[groups];
    std::memcpy (a, c.s1, sizeof a);
    std::memcpy (b, c.s2, sizeof b);
    std::memcpy (band, c.band, sizeof band);
    std::memcpy (low, c.low, sizeof low);
    for (int n = 0; n < count; ++n, in += 8 * groups, out += 8 * groups)
        for (int i = 0; i < groups; ++i)
        {
            Wide x, y;
            std::memcpy (&x, in + 8 * i, sizeof x);
            std::memcpy (&y, out + 8 * i, sizeof y);
            const Wide v = p * a[i] + r * (x - b[i]), up = rise * v, w = b[i] + up;
            a[i] = v + v - a[i];
            b[i] = w + up;
            y = y + band[i] * v + low[i] * w;
            std::memcpy (out + 8 * i, &y, sizeof y);
        }
    std::memcpy (c.s1, a, sizeof a);
    std::memcpy (c.s2, b, sizeof b);

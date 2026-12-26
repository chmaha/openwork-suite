    for (size_t r = 0; r < rows; r += 8)
        for (size_t c = 0; c < columns; c += 8)
        {
#if defined(__GNUC__)
            Wide a[8], b[8];
            for (size_t i = 0; i < 8; ++i) std::memcpy (&a[i], from + (r + i) * fromStep + c, sizeof (Wide));
            for (size_t i = 0; i < 8; i += 2)
            {
                b[i] = __builtin_shufflevector (a[i], a[i + 1], 0, 8, 1, 9, 4, 12, 5, 13);
                b[i + 1] = __builtin_shufflevector (a[i], a[i + 1], 2, 10, 3, 11, 6, 14, 7, 15);
            }
            for (size_t i = 0; i < 8; i += 4)
                for (size_t k = 0; k < 2; ++k)
                {
                    a[i + 2 * k] = __builtin_shufflevector (b[i + k], b[i + k + 2], 0, 1, 8, 9, 4, 5, 12, 13);
                    a[i + 2 * k + 1] = __builtin_shufflevector (b[i + k], b[i + k + 2], 2, 3, 10, 11, 6, 7, 14, 15);
                }
            for (size_t i = 0; i < 4; ++i)
            {
                b[i] = __builtin_shufflevector (a[i], a[i + 4], 0, 1, 2, 3, 8, 9, 10, 11);
                b[i + 4] = __builtin_shufflevector (a[i], a[i + 4], 4, 5, 6, 7, 12, 13, 14, 15);
            }
            for (size_t i = 0; i < 8; ++i) std::memcpy (to + (c + i) * toStep + r, &b[i], sizeof (Wide));
#else
            for (size_t i = 0; i < 8; ++i)
                for (size_t k = 0; k < 8; ++k) to[(c + k) * toStep + r + i] = from[(r + i) * fromStep + c + k];
#endif
        }

#pragma once

namespace openwork::reverb
{
struct Lines { float g, k; float *s1, *s2; const float *band, *low; };
void absorbLines (const Lines&, const float* in, float* out, int count);
}

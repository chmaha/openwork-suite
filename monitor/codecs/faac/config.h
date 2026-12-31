#pragma once
#define PACKAGE "faac"
#define PACKAGE_VERSION "2.2.0"
#define FAAC_SBR_DECIMATION 1
#define MAX_CHANNELS 2
#if (defined (__SSE2__) || defined (_M_X64)) && ! defined (_M_ARM64EC)
#define HAVE_SSE2 1
#define HAVE_IMMINTRIN_H 1
#endif

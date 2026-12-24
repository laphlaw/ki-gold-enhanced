// This file is part of the modified VADPCM encoder, MPL 2.0.
#pragma once
#include <math.h>

// Some Windows CRT implementations round the product to float before
// adding. Keep the full product of the two float inputs until the sum.
#ifdef _WIN32
#define VADPCM_MADD(x, y, z) ((float)((double)(x) * (double)(y) + (double)(z)))
#else
#define VADPCM_MADD(x, y, z) fmaf((x), (y), (z))
#endif

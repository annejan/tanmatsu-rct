// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-or-later
//
// stb_vorbis (public domain, components/openrct2/stb) for rct_mixer.c: the
// sound files of RollerCoaster Tycoon Classic are Ogg Vorbis.
#pragma GCC diagnostic ignored "-Wall"
#pragma GCC diagnostic ignored "-Wextra"
#pragma GCC diagnostic ignored "-Wunused-value"
#pragma GCC diagnostic ignored "-Wmaybe-uninitialized"
#define STB_VORBIS_NO_PUSHDATA_API
// The tables of a decoder (its window and the factors of its transform) are
// thousands of sines and cosines. As double they are computed in software on
// the badge, which has floating point hardware for float only.
#include <math.h>
#define sin(x) sinf((float)(x))
#define cos(x) cosf((float)(x))
#include "../../stb/stb_vorbis.c"

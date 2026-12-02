/* SPDX-License-Identifier: GPL-3.0-only */
/* SLOOP boot splash: the logo (tools/gen_logo.py -> sloop_logo.h: 16 colours, RLE runs of
 * (run - 1) << 4 | colour), drawn into the canvas in bands of at most 120 rows. */
#if BEATBOX
/* Four parts on a shared sixteenth-note grid. The lead bends above the chords,
 * bass and drum hits, using the same colours as the player. */
static void mashine_score(void)
{
    static const uint8_t lead[][2] = {
        {24,24},{58,24},{68,21},{86,7},{98,7},{105,11},{113,5},{120,10},
        {128,5},{136,8},{153,8},{165,11},{185,21},{201,21},{215,16}
    };
    static const uint16_t drums = 0x5955u;
    const uint16_t grid = RGB(38, 42, 49);
    cv_begin(240, 83, C_BLACK);
    for (unsigned i = 0; i <= 16; i++)
        cv_rect(24 + 12 * i, 0, 1, 83, i % 4u ? RGB(18, 21, 26) : grid);
    for (unsigned i = 0; i < 4; i++)
        cv_rect(24, 30 + 17 * i, 193, 1, grid);
    for (unsigned i = 1; i < NELEM(lead); i++)
        for (unsigned w = 0; w < 3; w++)
            cv_line(lead[i-1][0], lead[i-1][1]+w, lead[i][0], lead[i][1]+w, TE_COL[2]);
    for (unsigned i = 0; i < 4; i++) {
        int x = 24 + 48 * i, transpose = (i == 1u || i == 2u) ? -3 : 0;
        cv_rect(x + 12, 36 + transpose, 27, 3, TE_COL[1]);
        cv_rect(x + 12, 42 + transpose, 27, 3, TE_COL[1]);
        cv_rect(x, 59 + transpose, i & 1u ? 20 : 32, 4, TE_COL[0]);
    }
    for (unsigned i = 0; i < 16; i++)
        if ((drums >> i) & 1u)
            cv_rect(24 + 12 * i, 74, i % 4u ? 5 : 9, 5, TE_COL[3]);
    cv_blit(0, 21);
}
#else
#include "sloop_logo.h"
static void sloop_logo_draw(uint32_t y0)
{
    uint32_t r0;
    for (r0 = 0; r0 < SLOOP_SPLASH_H; r0 += 120u) {
        uint32_t rows = SLOOP_SPLASH_H - r0 > 120u ? 120u : SLOOP_SPLASH_H - r0;
        uint32_t lo = r0 * SLOOP_SPLASH_W, hi = (r0 + rows) * SLOOP_SPLASH_W, pos = 0, i;
        cv_begin(SLOOP_SPLASH_W, rows, C_BLACK);
        for (i = 0; i < sizeof SLOOP_SPLASH_RLE && pos < hi; i++) {
            uint32_t run = (SLOOP_SPLASH_RLE[i] >> 4) + 1u, c = SLOOP_SPLASH_RLE[i] & 15u, p;
            if (c && pos + run > lo)
                for (p = pos < lo ? lo : pos; p < pos + run && p < hi; p++)
                    cv_px[p - lo] = swap16(SLOOP_SPLASH_PAL[c]);
            pos += run;
        }
        cv_blit((240u - SLOOP_SPLASH_W) / 2u, y0 + r0);
    }
}
#endif

/* the boot screen: the logo, the version, where it comes from */
static void sloop_splash(void)
{
    lcd_fill(0, 0, 240, 240, C_BLACK);
#if BEATBOX
    mashine_score();
    draw_text_box(0, 116, 240, &FONT_L, "Mashine 4 MPE", C_WHITE, 1);
    draw_text_box(0, 154, 240, &FONT_S, "FM-1 / LinnStrument", RGB(172, 180, 191), 1);
#else
    sloop_logo_draw(10);
#endif
    const char *v = FELUCCA_VERSION;
    char vb[24];
#if BEATBOX
    for (const char *p = v; *p; p++) {
        if (*p != '.') continue;
        const char *start = p;
        while (start > v && start[-1] >= '0' && start[-1] <= '9') start--;
        if (start < p) { v = start; break; }
    }
#else
    if (v[0] == 'C' && v[1] == 'L' && v[7] == ' ')
        v += 8;                                         /* "CLIPPER 0.1" -> "0.1" under the wordmark */
#endif
    {   /* (1.0) "1.0 EXP" -> "1.0 EXPERIMENTAL": the boot screen says it whole */
        uint32_t n = 0;
        while (v[n] && n < 12u)
            vb[n] = v[n], n++;
        vb[n] = 0;
        if (n >= 4u && vb[n - 4] == ' ' && vb[n - 3] == 'E' && vb[n - 2] == 'X' && vb[n - 1] == 'P' && !v[n])
            str_cpy(vb + n, "ERIMENTAL", 10);
        v = vb;
    }
    cv_begin(240, 36, C_BLACK);
    cv_text(120 - text_w(&FONT_S, v) / 2, 0, &FONT_S, v, RGB(196, 196, 204));
    cv_text(120 - text_w(&FONT_S, "based on felucca") / 2, 18, &FONT_S, "based on felucca", RGB(96, 96, 104));
    cv_blit(0, 202);
}

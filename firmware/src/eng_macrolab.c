/* SPDX-License-Identifier: GPL-3.0-only
 * MacroLab Folded FM. A half-rate sine phase-modulates B. B drives
 * the carrier, which blends with its sine fold and ring product.
 * FM-1 additions: transient index, slight beating and live X-MOD. */
static const char *const ML_RATIOS[] = {
    ".5","1","1.5","2","2.5","3","3.5","4","4.5","5","5.5","6","6.5","7","7.5","8"
};

static void macrolab_render(track_t *t, voice_t *v, int32_t *out, uint32_t n, const vmod_t *m)
{
    uint32_t a = v->ph[0], b = v->ph[1], c = v->ph[2];
    uint32_t inc = m->inc > 0x33333333u ? 0x33333333u : m->inc;
    uint32_t ratio = 1u + (uint32_t)clamp(t->p[P_E0], 0, 15);
    uint32_t b_inc = (inc >> 4) * ratio;
    b_inc = b_inc > 0x0E000000u ? 0x70000000u : b_inc << 3;
    b_inc += (inc >> 14) * t->p[P_E5];
    int32_t strike = ((t->p[P_E4] * (int32_t)v->vel) >> 7) * (m->envq15 >> 8) >> 7;
    int32_t depth = clamp(t->p[P_E1] + strike + t->p[P_E7] / 2 + (m->shape >> 8) - 64, 0, 127);
    int32_t target = depth * 1280;
    /* Reduce upper partials above 4 kHz. Keep the carrier in tune. */
    if (inc > 0x17380000u)
        target = (target >> 4) * (int32_t)(0x17380000u / (inc >> 4));
    int32_t index = v->s[0], fold = t->p[P_E2], ring = t->p[P_E3];
    int32_t lp1 = v->s[2], lp2 = v->s[3];
    tsvf_t filter;
    tsvf_coef(&filter, (t->p[P_E6] << 8) + m->cutoff, 12);
    for (uint32_t i = 0; i < n; i++) {
        index += (target - index) >> 7;
        a += inc; b += b_inc; c += inc >> 1;
        int32_t mod = osc_sine(b + (uint32_t)osc_sine(c) * (uint32_t)(index / 5));
        int32_t y = osc_sine(a + (uint32_t)mod * (uint32_t)index);
        int32_t product = mulq15(y, mod);
        if (fold) {
            int32_t bent = osc_sine((uint32_t)y * (uint32_t)(20860 + fold * 1149));
            y += ((bent - y) * fold) >> 7;
        }
        y += ((product - y) * ring) >> 7;
        out[i] += voice_amp(tsvf_lp(&filter, y / 2, &lp1, &lp2) * 2, m, i);
    }
    v->ph[0] = a; v->ph[1] = b; v->ph[2] = c;
    v->s[0] = index; v->s[2] = lp1; v->s[3] = lp2;
}

static const preset_t MACROLAB_PRESETS[] = {
    {"HANG DING",  {3,3,0,16,23,9,90,2}, {2,87,32,68}, FX(0,4,6,20)},
    {"PAN HALO",   {5,4,1,24,14,19,84,5},{5,84,32,77}, FX(0,9,12,28)},
    {"SUB FLOOR",  {1,2,0,0,5,0,62,1},   {1,42,115,17},FX(0,0,0,0)},
    {"PULSE BASS", {1,6,7,2,17,0,64,4},  {1,42,96,19}, FX(0,0,0,0)},
    {"WORN EP",    {5,2,2,6,20,12,81,2}, {1,63,42,47}, FX(0,12,3,10)},
    {"DUB STAB",   {3,6,6,4,19,25,72,4}, {2,60,40,43}, FX(0,8,35,14)},
    {"THROAT",     {1,14,6,3,6,8,78,7},  {11,65,103,37},FX(0,0,6,12)},
    {"CINDER",     {3,9,14,1,4,15,86,8}, {8,64,99,43}, FX(2,5,4,14)},
    {"LOW FOG",    {1,8,5,11,6,73,57,9}, {60,84,107,72},FX(0,19,0,19)},
    {"WET TAPE",   {1,11,2,3,6,109,67,8},{45,76,102,62},FX(1,16,9,15)},
    {"STEEL VEIL", {7,8,4,46,9,81,82,9}, {62,76,89,68}, FX(0,13,10,23)},
    {"GLASS BOW",  {5,6,2,12,8,52,89,4}, {40,82,105,55},FX(0,5,9,24)},
    {"HOLLOW PIPE",{3,5,0,3,7,2,78,1},   {16,67,104,39},FX(0,3,6,9)},
    {"DARK BRASS", {1,16,4,7,9,11,76,12},{25,66,105,43},FX(0,6,5,10)},
    {"FELT TINE",  {7,3,0,12,13,4,78,1}, {2,64,28,44}, FX(0,4,8,11)},
    {"BOWED IRON", {5,16,8,25,6,49,74,10},{27,74,99,56},FX(1,7,4,25)}
};
#define ML_PARAM(n,d) {n,F_PCT,0,127,d,0,0}
static const engine_t ENG_MACROLAB = {
    "MACROLAB", {"FOLDED FM","COLOUR"},
    {{"RATIO",F_ENUM,0,15,3,ML_RATIOS,0}, ML_PARAM("INDEX",3), ML_PARAM("FOLD",0), ML_PARAM("RING",16),
     ML_PARAM("STRIKE",23), ML_PARAM("DRIFT",9), ML_PARAM("TONE",90), ML_PARAM("X-MOD",2)},
    MACROLAB_PRESETS, sizeof(MACROLAB_PRESETS)/sizeof(preset_t), 1,
    ku_note_on, macrolab_render, 0xFF00, {P_E0,P_E1,P_E2,P_E3}
};
#undef ML_PARAM

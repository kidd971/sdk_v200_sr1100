/** @file  swc_cfg_pa_step.h
 *  @brief TX power ladder for the coordinator's AUDIO frames only, in ~2 dB steps.
 *
 *  Active when the build defines TX_PA_STEP (-4..3, CMake forwards it; -4 = every entry 0/7, the floor). Only the DG audio tables
 *  (TX_AUDIO_* for fb=0 and TX_AUDIO_FB_BAND_x for the fallback rungs) are rewritten; ACK, data,
 *  data-ACK and everything on the node keep the stock tables, and the pulse count stays 1, so one
 *  HS image pairs with every step and the HS->DG direction is a constant.
 *
 *  Scale (from the 7-row TX_PA_LEVEL table measured at 7.5 GHz): ~0.65 dB per gain code,
 *  ~0.9 dB per width code. Gain codes are inverted (0 = max). One step is therefore:
 *    down: gain +3 codes (~-2 dB). Past gain 7 the remainder moves to width (-1 code per ~0.9 dB).
 *    up:   gain -> 0 and width +2 codes (~+2 dB, +2.6 dB on a band that started at gain 1).
 *          Width saturates at 7: band 4 (stock 5/0 on fb3) tops out one step up, band 3 two steps.
 *  The stock entries are repeated here because the preprocessor cannot read the table it replaces.
 *  Included at the end of swc_cfg_coord.h only.
 */
#ifndef SWC_CFG_PA_STEP_H_
#define SWC_CFG_PA_STEP_H_

#if defined(TX_PA_STEP) && (TX_PA_STEP != 0)

#if defined(TX_PA_PULSE_WIDTH)
#error "TX_PA_STEP and TX_PA_LEVEL are exclusive"
#endif
#if (TX_PA_STEP < -4) || (TX_PA_STEP > 3)
#error "TX_PA_STEP must be -4..3"
#endif

#define PA_CLAMP(x) ((x) < 0 ? 0 : ((x) > 7 ? 7 : (x)))

#if TX_PA_STEP == -4
/* Floor: narrowest pulse, most attenuation, on every entry. Not on the measured table. */
#define PA_W(w, g) 0
#define PA_G(w, g) 7
#elif TX_PA_STEP > 0
#define PA_W(w, g) PA_CLAMP((w) + 2 * (TX_PA_STEP))
#define PA_G(w, g) 0
#else
#define PA_GSUM(g) ((g) + 3 * (-(TX_PA_STEP)))
#define PA_EXC(g) (PA_GSUM(g) > 7 ? PA_GSUM(g) - 7 : 0)
#define PA_W(w, g) PA_CLAMP((w) - (2 * PA_EXC(g) + 2) / 3)
#define PA_G(w, g) PA_CLAMP(PA_GSUM(g))
#endif

/* fb=0 (main mode), one entry per band: stock 1/5 1/5 1/4 1/2 */
#undef TX_AUDIO_PULSE_WIDTH
#undef TX_AUDIO_PULSE_GAIN
#define TX_AUDIO_PULSE_WIDTH {PA_W(1, 5), PA_W(1, 5), PA_W(1, 4), PA_W(1, 2)}
#define TX_AUDIO_PULSE_GAIN  {PA_G(1, 5), PA_G(1, 5), PA_G(1, 4), PA_G(1, 2)}

/* Fallback rungs, one row per band, entries fb=1 fb=2 fb=3. Stock:
 *   band 1: 2/5 3/4 3/1    band 2: 2/5 3/4 3/1    band 3: 2/4 3/3 4/0    band 4: 2/3 4/3 5/0 */
#undef TX_AUDIO_FB_BAND_1_PULSE_WIDTH
#undef TX_AUDIO_FB_BAND_1_PULSE_GAIN
#undef TX_AUDIO_FB_BAND_2_PULSE_WIDTH
#undef TX_AUDIO_FB_BAND_2_PULSE_GAIN
#undef TX_AUDIO_FB_BAND_3_PULSE_WIDTH
#undef TX_AUDIO_FB_BAND_3_PULSE_GAIN
#undef TX_AUDIO_FB_BAND_4_PULSE_WIDTH
#undef TX_AUDIO_FB_BAND_4_PULSE_GAIN
#define TX_AUDIO_FB_BAND_1_PULSE_WIDTH {PA_W(2, 5), PA_W(3, 4), PA_W(3, 1)}
#define TX_AUDIO_FB_BAND_1_PULSE_GAIN  {PA_G(2, 5), PA_G(3, 4), PA_G(3, 1)}
#define TX_AUDIO_FB_BAND_2_PULSE_WIDTH {PA_W(2, 5), PA_W(3, 4), PA_W(3, 1)}
#define TX_AUDIO_FB_BAND_2_PULSE_GAIN  {PA_G(2, 5), PA_G(3, 4), PA_G(3, 1)}
#define TX_AUDIO_FB_BAND_3_PULSE_WIDTH {PA_W(2, 4), PA_W(3, 3), PA_W(4, 0)}
#define TX_AUDIO_FB_BAND_3_PULSE_GAIN  {PA_G(2, 4), PA_G(3, 3), PA_G(4, 0)}
#define TX_AUDIO_FB_BAND_4_PULSE_WIDTH {PA_W(2, 3), PA_W(4, 3), PA_W(5, 0)}
#define TX_AUDIO_FB_BAND_4_PULSE_GAIN  {PA_G(2, 3), PA_G(4, 3), PA_G(5, 0)}

#endif /* TX_PA_STEP != 0 */

#endif /* SWC_CFG_PA_STEP_H_ */

/** @file  swc_cfg_pa_step_node.h
 *  @brief TX power ladder for everything the NODE (headset) transmits, in ~2 dB steps.
 *
 *  Active when the build defines TX_PA_STEP_NODE (-4..3, CMake forwards it; -4 = every entry 0/7, the floor). The node-side mirror of
 *  swc_cfg_pa_step.h: all five node TX tables (audio uplink fb=0 and fallback, ACK, data, data-ACK)
 *  move together by the same rule, pulse count stays 1, nothing on the coordinator changes, so a stock
 *  (or TX_PA_STEP) DG image pairs with every step. Same scale assumptions as swc_cfg_pa_step.h:
 *  ~0.65 dB per gain code (inverted, 0 = max), ~0.9 dB per width code; down = gain +3 codes per step
 *  spilling into width past 7, up = gain 0 and width +2 per step. Width saturates at 7: the ACK (5/1)
 *  and the uplink fb rung (4/x) top out at +1, so the up side is about +2.5 dB at most without a pulse
 *  count change. Stock entries repeated here because the preprocessor cannot read the table it replaces.
 *  Included at the end of swc_cfg_node.h only.
 */
#ifndef SWC_CFG_PA_STEP_NODE_H_
#define SWC_CFG_PA_STEP_NODE_H_

#if defined(TX_PA_STEP_NODE) && (TX_PA_STEP_NODE != 0)

#if defined(TX_PA_PULSE_WIDTH)
#error "TX_PA_STEP_NODE and TX_PA_LEVEL are exclusive"
#endif
#if (TX_PA_STEP_NODE < -4) || (TX_PA_STEP_NODE > 3)
#error "TX_PA_STEP_NODE must be -4..3"
#endif

#define PAN_CLAMP(x) ((x) < 0 ? 0 : ((x) > 7 ? 7 : (x)))

#if TX_PA_STEP_NODE == -4
/* Floor: narrowest pulse, most attenuation, on every entry. Not on the measured table. */
#define PAN_W(w, g) 0
#define PAN_G(w, g) 7
#elif TX_PA_STEP_NODE > 0
#define PAN_W(w, g) PAN_CLAMP((w) + 2 * (TX_PA_STEP_NODE))
#define PAN_G(w, g) 0
#else
#define PAN_GSUM(g) ((g) + 3 * (-(TX_PA_STEP_NODE)))
#define PAN_EXC(g) (PAN_GSUM(g) > 7 ? PAN_GSUM(g) - 7 : 0)
#define PAN_W(w, g) PAN_CLAMP((w) - (2 * PAN_EXC(g) + 2) / 3)
#define PAN_G(w, g) PAN_CLAMP(PAN_GSUM(g))
#endif

/* Stock node tables, one entry per band:
 *   audio fb=0  3/4 3/4 3/3 3/2     audio fb   4/2 4/2 4/1 4/0     ack  5/1 x4
 *   data        6/2 6/2 6/1 6/0     data-ack   6/3 6/3 6/2 7/2 */
#undef TX_AUDIO_PULSE_WIDTH
#undef TX_AUDIO_PULSE_GAIN
#undef TX_AUDIO_FB_PULSE_WIDTH
#undef TX_AUDIO_FB_PULSE_GAIN
#undef TX_ACK_PULSE_WIDTH
#undef TX_ACK_PULSE_GAIN
#undef TX_DATA_PULSE_WIDTH
#undef TX_DATA_PULSE_GAIN
#undef TX_DATA_ACK_PULSE_WIDTH
#undef TX_DATA_ACK_PULSE_GAIN
#define TX_AUDIO_PULSE_WIDTH    {PAN_W(3, 4), PAN_W(3, 4), PAN_W(3, 3), PAN_W(3, 2)}
#define TX_AUDIO_PULSE_GAIN     {PAN_G(3, 4), PAN_G(3, 4), PAN_G(3, 3), PAN_G(3, 2)}
#define TX_AUDIO_FB_PULSE_WIDTH {PAN_W(4, 2), PAN_W(4, 2), PAN_W(4, 1), PAN_W(4, 0)}
#define TX_AUDIO_FB_PULSE_GAIN  {PAN_G(4, 2), PAN_G(4, 2), PAN_G(4, 1), PAN_G(4, 0)}
#define TX_ACK_PULSE_WIDTH      {PAN_W(5, 1), PAN_W(5, 1), PAN_W(5, 1), PAN_W(5, 1)}
#define TX_ACK_PULSE_GAIN       {PAN_G(5, 1), PAN_G(5, 1), PAN_G(5, 1), PAN_G(5, 1)}
#define TX_DATA_PULSE_WIDTH     {PAN_W(6, 2), PAN_W(6, 2), PAN_W(6, 1), PAN_W(6, 0)}
#define TX_DATA_PULSE_GAIN      {PAN_G(6, 2), PAN_G(6, 2), PAN_G(6, 1), PAN_G(6, 0)}
#define TX_DATA_ACK_PULSE_WIDTH {PAN_W(6, 3), PAN_W(6, 3), PAN_W(6, 2), PAN_W(7, 2)}
#define TX_DATA_ACK_PULSE_GAIN  {PAN_G(6, 3), PAN_G(6, 3), PAN_G(6, 2), PAN_G(7, 2)}

#endif /* TX_PA_STEP_NODE != 0 */

#endif /* SWC_CFG_PA_STEP_NODE_H_ */

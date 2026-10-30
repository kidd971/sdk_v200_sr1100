/** @file  swc_cfg_pa_override.h
 *  @brief PA bench override: one fixed pulse width/gain for audio and ACK TX, whatever the band.
 *
 *  Active only when the build defines TX_PA_PULSE_WIDTH and TX_PA_PULSE_GAIN (CMake TX_PA_LEVEL).
 *  The pulse count is applied through SR1100_PULSE_COUNT in swc_cfg.h. Data frames keep their
 *  own tables. Included at the end of swc_cfg_coord.h and swc_cfg_node.h.
 */
#ifndef SWC_CFG_PA_OVERRIDE_H_
#define SWC_CFG_PA_OVERRIDE_H_

#if defined(TX_PA_PULSE_WIDTH) && defined(TX_PA_PULSE_GAIN)

/* Five entries covers MAX_CHANNEL_NUMBER, so the same initializer fits every table below. */
#define PA_FILL(v) \
    {              \
        v, v, v, v, v}

#undef TX_AUDIO_PULSE_WIDTH
#undef TX_AUDIO_PULSE_GAIN
#undef TX_ACK_PULSE_WIDTH
#undef TX_ACK_PULSE_GAIN
#undef TX_DATA_ACK_PULSE_WIDTH
#undef TX_DATA_ACK_PULSE_GAIN
#define TX_AUDIO_PULSE_WIDTH PA_FILL(TX_PA_PULSE_WIDTH)
#define TX_AUDIO_PULSE_GAIN PA_FILL(TX_PA_PULSE_GAIN)
#define TX_ACK_PULSE_WIDTH PA_FILL(TX_PA_PULSE_WIDTH)
#define TX_ACK_PULSE_GAIN PA_FILL(TX_PA_PULSE_GAIN)
#define TX_DATA_ACK_PULSE_WIDTH PA_FILL(TX_PA_PULSE_WIDTH)
#define TX_DATA_ACK_PULSE_GAIN PA_FILL(TX_PA_PULSE_GAIN)

/* Audio fallback: coordinator has one table per band, node has a single table. */
#ifdef TX_AUDIO_FB_BAND_1_PULSE_WIDTH
#undef TX_AUDIO_FB_BAND_1_PULSE_WIDTH
#undef TX_AUDIO_FB_BAND_1_PULSE_GAIN
#undef TX_AUDIO_FB_BAND_2_PULSE_WIDTH
#undef TX_AUDIO_FB_BAND_2_PULSE_GAIN
#undef TX_AUDIO_FB_BAND_3_PULSE_WIDTH
#undef TX_AUDIO_FB_BAND_3_PULSE_GAIN
#undef TX_AUDIO_FB_BAND_4_PULSE_WIDTH
#undef TX_AUDIO_FB_BAND_4_PULSE_GAIN
#define TX_AUDIO_FB_BAND_1_PULSE_WIDTH PA_FILL(TX_PA_PULSE_WIDTH)
#define TX_AUDIO_FB_BAND_1_PULSE_GAIN PA_FILL(TX_PA_PULSE_GAIN)
#define TX_AUDIO_FB_BAND_2_PULSE_WIDTH PA_FILL(TX_PA_PULSE_WIDTH)
#define TX_AUDIO_FB_BAND_2_PULSE_GAIN PA_FILL(TX_PA_PULSE_GAIN)
#define TX_AUDIO_FB_BAND_3_PULSE_WIDTH PA_FILL(TX_PA_PULSE_WIDTH)
#define TX_AUDIO_FB_BAND_3_PULSE_GAIN PA_FILL(TX_PA_PULSE_GAIN)
#define TX_AUDIO_FB_BAND_4_PULSE_WIDTH PA_FILL(TX_PA_PULSE_WIDTH)
#define TX_AUDIO_FB_BAND_4_PULSE_GAIN PA_FILL(TX_PA_PULSE_GAIN)
#endif
#ifdef TX_AUDIO_FB_PULSE_WIDTH
#undef TX_AUDIO_FB_PULSE_WIDTH
#undef TX_AUDIO_FB_PULSE_GAIN
#define TX_AUDIO_FB_PULSE_WIDTH PA_FILL(TX_PA_PULSE_WIDTH)
#define TX_AUDIO_FB_PULSE_GAIN PA_FILL(TX_PA_PULSE_GAIN)
#endif

#endif /* TX_PA_PULSE_WIDTH && TX_PA_PULSE_GAIN */

#endif /* SWC_CFG_PA_OVERRIDE_H_ */

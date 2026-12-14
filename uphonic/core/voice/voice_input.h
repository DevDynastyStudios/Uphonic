
typedef struct
{
	bool receiving;
	bool voiced;
	float midi;
	float level_db;
	bool poly;
	uint8_t key_count;
	uint8_t keys[8];
}
Uph_VoiceReadout;

void uph_voice_input_feed(
	const float *stereo,
	uint32_t frame_count,
	uint32_t sample_rate
);

void uph_voice_input_set_enabled(
	bool enabled
);

bool uph_voice_input_enabled(void);

void uph_voice_input_set_scale(
	uint16_t mask,
	uint8_t root
);

void uph_voice_input_apply_settings(void);

Uph_VoiceReadout uph_voice_input_readout(void);

void uph_voice_input_shutdown(void);

#define UPH_VOICE_RING_SIZE		65536u
#define UPH_VOICE_CHUNK			1024u
#define UPH_VOICE_IDLE_MS		3
#define UPH_VOICE_DISABLED_MS	20
#define UPH_VOICE_STALE_SECONDS	0.5f

_Static_assert((UPH_VOICE_RING_SIZE & (UPH_VOICE_RING_SIZE - 1)) == 0, "must be power of two");

typedef struct
{
	_Atomic float ring[UPH_VOICE_RING_SIZE];
	_Atomic uint64_t write_pos;
	_Atomic uint32_t sample_rate;

	_Atomic uint32_t anchor_seq;
	_Atomic uint64_t anchor_frames;
	_Atomic float anchor_time;

	_Atomic bool enabled;
	_Atomic bool stop;
	Naui_Thread thread;

	volatile ma_spinlock config_lock;
	Uph_VoiceConfig config;
	_Atomic float latency_seconds;

	_Atomic bool readout_receiving;
	_Atomic bool readout_voiced;
	_Atomic float readout_midi;
	_Atomic float readout_level_db;
	_Atomic bool readout_poly;
	_Atomic uint32_t readout_keys_lo;
	_Atomic uint32_t readout_keys_hi;
	_Atomic uint32_t readout_key_count;
}
Uph_VoiceInputState;

static Uph_VoiceInputState uph__voice_input_state;
static Uph_VoiceTracker uph__voice_tracker;
static Uph_PolyTracker uph__voice_poly_tracker;

static void uph__voice_input_ensure_config(void)
{
	Uph_VoiceInputState *state = &uph__voice_input_state;
	static _Atomic bool ready;
	if (atomic_load_explicit(&ready, memory_order_acquire))
		return;

	ma_spinlock_lock(&state->config_lock);
	if (!atomic_load_explicit(&ready, memory_order_relaxed))
	{
		uph_voice_config_default(&state->config);
		atomic_store_explicit(&ready, true, memory_order_release);
	}
	ma_spinlock_unlock(&state->config_lock);
}

typedef struct
{
	double anchor_frames;
	double stream_offset;
	float anchor_time;
	float sample_rate;
	float latency_seconds;
}
Uph_VoiceEmitContext;

static void uph__voice_input_emit(void *user, const Uph_VoiceEvent *event)
{
	const Uph_VoiceEmitContext *context = user;

	double seconds_ago = (context->anchor_frames - (event->position + context->stream_offset)) / (double)context->sample_rate;
	if (seconds_ago < 0.0)
		seconds_ago = 0.0;

	const float time = context->anchor_time - (float)seconds_ago - context->latency_seconds;
	if (event->retune)
		uph_midi_dispatch_retune(event->from_key, event->key, event->velocity, time);
	else
		uph_midi_dispatch_note(event->note_on, event->key, event->velocity, time, true);
}

static void uph__voice_input_read_anchor(Uph_VoiceInputState *state, double *frames, float *time)
{
	for (;;)
	{
		const uint32_t before = atomic_load_explicit(&state->anchor_seq, memory_order_acquire);
		*frames = (double)atomic_load_explicit(&state->anchor_frames, memory_order_relaxed);
		*time = atomic_load_explicit(&state->anchor_time, memory_order_relaxed);
		atomic_thread_fence(memory_order_acquire);
		const uint32_t after = atomic_load_explicit(&state->anchor_seq, memory_order_relaxed);
		if (before == after && (before & 1u) == 0)
			return;
	}
}

static void uph__voice_input_refresh_context(Uph_VoiceInputState *state, Uph_VoiceEmitContext *context, uint64_t stream_offset, uint32_t sample_rate)
{
	uph__voice_input_read_anchor(state, &context->anchor_frames, &context->anchor_time);
	context->stream_offset = (double)stream_offset;
	context->sample_rate = sample_rate > 0 ? (float)sample_rate : 48000.0f;
	context->latency_seconds = atomic_load_explicit(&state->latency_seconds, memory_order_relaxed);
}

void uph_voice_input_feed(const float *stereo, uint32_t frame_count, uint32_t sample_rate)
{
	Uph_VoiceInputState *state = &uph__voice_input_state;
	if (!atomic_load_explicit(&state->enabled, memory_order_relaxed) || !stereo || frame_count == 0)
		return;

	atomic_store_explicit(&state->sample_rate, sample_rate, memory_order_relaxed);

	const uint64_t write = atomic_load_explicit(&state->write_pos, memory_order_relaxed);
	for (uint32_t f = 0; f < frame_count; f++)
		atomic_store_explicit(&state->ring[(write + f) & (UPH_VOICE_RING_SIZE - 1)], 0.5f * (stereo[f * 2 + 0] + stereo[f * 2 + 1]), memory_order_relaxed);

	const uint64_t end = write + frame_count;
	atomic_store_explicit(&state->write_pos, end, memory_order_release);

	const uint32_t seq = atomic_load_explicit(&state->anchor_seq, memory_order_relaxed);
	atomic_store_explicit(&state->anchor_seq, seq + 1, memory_order_relaxed);
	atomic_thread_fence(memory_order_release);
	atomic_store_explicit(&state->anchor_frames, end, memory_order_relaxed);
	atomic_store_explicit(&state->anchor_time, naui_time(), memory_order_relaxed);
	atomic_store_explicit(&state->anchor_seq, seq + 2, memory_order_release);
}

static void uph__voice_input_tracker_init(Uph_VoiceMode mode, uint32_t sample_rate)
{
	if (mode == UPH_VOICE_MODE_POLY) uph_poly_tracker_init(&uph__voice_poly_tracker, (float)sample_rate);
	else uph_voice_tracker_init(&uph__voice_tracker, (float)sample_rate);
}

static void uph__voice_input_tracker_release(Uph_VoiceMode mode, Uph_VoiceEmitContext *context)
{
	if (mode == UPH_VOICE_MODE_POLY) uph_poly_tracker_release_all(&uph__voice_poly_tracker, uph__voice_input_emit, context);
	else uph_voice_tracker_release_all(&uph__voice_tracker, uph__voice_input_emit, context);
}

static void uph__voice_input_tracker_process(Uph_VoiceMode mode, const Uph_VoiceConfig *config, const float *chunk, uint32_t count, Uph_VoiceEmitContext *context)
{
	if (mode == UPH_VOICE_MODE_POLY) uph_poly_tracker_process(&uph__voice_poly_tracker, config, chunk, count, uph__voice_input_emit, context);
	else uph_voice_tracker_process(&uph__voice_tracker, config, chunk, count, uph__voice_input_emit, context);
}

static void uph__voice_input_publish_readout(Uph_VoiceInputState *state, Uph_VoiceMode mode, bool receiving)
{
	atomic_store_explicit(&state->readout_receiving, receiving, memory_order_relaxed);
	atomic_store_explicit(&state->readout_poly, mode == UPH_VOICE_MODE_POLY, memory_order_relaxed);
	if (mode == UPH_VOICE_MODE_POLY)
	{
		const Uph_PolyTracker *poly = &uph__voice_poly_tracker;
		uint32_t lo = 0, hi = 0;
		const uint32_t count = poly->readout_count < 8 ? poly->readout_count : 8;
		for (uint32_t i = 0; i < count; i++)
		{
			if (i < 4) lo |= (uint32_t)poly->readout_keys[i] << (8 * i);
			else hi |= (uint32_t)poly->readout_keys[i] << (8 * (i - 4));
		}
		atomic_store_explicit(&state->readout_keys_lo, lo, memory_order_relaxed);
		atomic_store_explicit(&state->readout_keys_hi, hi, memory_order_relaxed);
		atomic_store_explicit(&state->readout_key_count, count, memory_order_relaxed);
		atomic_store_explicit(&state->readout_voiced, count > 0, memory_order_relaxed);
		atomic_store_explicit(&state->readout_level_db, poly->readout_level_db, memory_order_relaxed);
		return;
	}
	atomic_store_explicit(&state->readout_key_count, 0, memory_order_relaxed);
	atomic_store_explicit(&state->readout_voiced, uph__voice_tracker.readout_voiced, memory_order_relaxed);
	atomic_store_explicit(&state->readout_midi, uph__voice_tracker.readout_midi, memory_order_relaxed);
	atomic_store_explicit(&state->readout_level_db, uph__voice_tracker.readout_level_db, memory_order_relaxed);
}

static int uph__voice_input_thread(void *arg)
{
	Uph_VoiceInputState *state = arg;
	float chunk[UPH_VOICE_CHUNK];

	bool tracker_ready = false;
	Uph_VoiceMode tracker_mode = UPH_VOICE_MODE_SINGLE;
	uint32_t tracker_rate = 0;
	uint64_t read_pos = 0;
	uint64_t stream_offset = 0;
	float last_fed_time = -1000.0f;
	uint64_t last_write = 0;
	Uph_VoiceEmitContext context = { 0 };

	while (!atomic_load_explicit(&state->stop, memory_order_acquire))
	{
		if (!atomic_load_explicit(&state->enabled, memory_order_acquire))
		{
			if (tracker_ready)
			{
				uph__voice_input_refresh_context(state, &context, stream_offset, tracker_rate);
				uph__voice_input_tracker_release(tracker_mode, &context);
				tracker_ready = false;
				atomic_store_explicit(&state->readout_receiving, false, memory_order_relaxed);
				atomic_store_explicit(&state->readout_voiced, false, memory_order_relaxed);
			}
			naui_thread_sleep_ms(UPH_VOICE_DISABLED_MS);
			continue;
		}

		const uint32_t sample_rate = atomic_load_explicit(&state->sample_rate, memory_order_relaxed);
		const uint64_t write = atomic_load_explicit(&state->write_pos, memory_order_acquire);
		if (sample_rate == 0)
		{
			naui_thread_sleep_ms(UPH_VOICE_IDLE_MS);
			continue;
		}

		ma_spinlock_lock(&state->config_lock);
		const Uph_VoiceMode wanted_mode = state->config.mode;
		ma_spinlock_unlock(&state->config_lock);

		if (!tracker_ready || tracker_rate != sample_rate || tracker_mode != wanted_mode || write - read_pos > UPH_VOICE_RING_SIZE - UPH_VOICE_CHUNK)
		{
			if (tracker_ready)
			{
				uph__voice_input_refresh_context(state, &context, stream_offset, tracker_rate);
				uph__voice_input_tracker_release(tracker_mode, &context);
			}
			uph__voice_input_tracker_init(wanted_mode, sample_rate);
			tracker_mode = wanted_mode;
			tracker_ready = true;
			tracker_rate = sample_rate;
			read_pos = write;
			stream_offset = write;
			last_write = write;
			continue;
		}

		const uint64_t available = write - read_pos;
		if (write != last_write)
		{
			last_write = write;
			last_fed_time = naui_time();
		}
		const bool receiving = naui_time() - last_fed_time < UPH_VOICE_STALE_SECONDS;

		if (available == 0)
		{
			uph__voice_input_publish_readout(state, tracker_mode, receiving);
			naui_thread_sleep_ms(UPH_VOICE_IDLE_MS);
			continue;
		}

		const uint32_t count = available > UPH_VOICE_CHUNK ? UPH_VOICE_CHUNK : (uint32_t)available;
		for (uint32_t i = 0; i < count; i++)
			chunk[i] = atomic_load_explicit(&state->ring[(read_pos + i) & (UPH_VOICE_RING_SIZE - 1)], memory_order_relaxed);

		if (atomic_load_explicit(&state->write_pos, memory_order_acquire) - read_pos > UPH_VOICE_RING_SIZE)
			continue;

		Uph_VoiceConfig config;
		ma_spinlock_lock(&state->config_lock);
		config = state->config;
		ma_spinlock_unlock(&state->config_lock);

		uph__voice_input_refresh_context(state, &context, stream_offset, sample_rate);

		uph__voice_input_tracker_process(tracker_mode, &config, chunk, count, &context);
		read_pos += count;
		uph__voice_input_publish_readout(state, tracker_mode, receiving);
	}

	if (tracker_ready)
	{
		uph__voice_input_refresh_context(state, &context, stream_offset, tracker_rate);
		uph__voice_input_tracker_release(tracker_mode, &context);
	}
	return 0;
}

void uph_voice_input_set_enabled(bool enabled)
{
	Uph_VoiceInputState *state = &uph__voice_input_state;

	uph__voice_input_ensure_config();

	if (enabled && !state->thread)
	{
		atomic_store_explicit(&state->stop, false, memory_order_release);
		state->thread = naui_thread_create(uph__voice_input_thread, state);
		if (!state->thread)
		{
			naui_log(NAUI_LOG_ERROR, "Failed to start the sing-to-note thread");
			return;
		}
	}

	if (enabled)
		uph_voice_input_apply_settings();

	atomic_store_explicit(&state->enabled, enabled, memory_order_release);
}

bool uph_voice_input_enabled(void)
{
	return atomic_load_explicit(&uph__voice_input_state.enabled, memory_order_relaxed);
}

void uph_voice_input_set_scale(uint16_t mask, uint8_t root)
{
	Uph_VoiceInputState *state = &uph__voice_input_state;
	uph__voice_input_ensure_config();

	ma_spinlock_lock(&state->config_lock);
	state->config.scale_mask = mask & 0x0FFFu;
	state->config.scale_root = root % 12;
	ma_spinlock_unlock(&state->config_lock);
}

void uph_voice_input_apply_settings(void)
{
	Uph_VoiceInputState *state = &uph__voice_input_state;
	const Uph_MIDISettings *midi = &uph_state.settings.midi;
	uph__voice_input_ensure_config();

	ma_spinlock_lock(&state->config_lock);
	state->config.gate_db = midi->voice_gate_db;
	state->config.retrigger_db = midi->voice_split_repeats ? UPH_VOICE_RETRIGGER_DB : 0.0f;
	state->config.mode = midi->voice_mode < UPH_VOICE_MODE_COUNT ? midi->voice_mode : UPH_VOICE_MODE_SINGLE;
	state->config.max_voices = midi->voice_max_notes;
	state->config.scale_snap = midi->voice_scale_snap;
	state->config.chord_type = midi->voice_chord_type;
	state->config.chord_mode = !midi->voice_chord_enabled ? UPH_VOICE_CHORD_OFF
		: (midi->voice_chord_top ? UPH_VOICE_CHORD_TOP : UPH_VOICE_CHORD_ROOT);
	ma_spinlock_unlock(&state->config_lock);

	atomic_store_explicit(&state->latency_seconds, (float)midi->voice_latency_ms * 0.001f, memory_order_relaxed);
}

Uph_VoiceReadout uph_voice_input_readout(void)
{
	const Uph_VoiceInputState *state = &uph__voice_input_state;
	Uph_VoiceReadout readout = {
		.receiving = atomic_load_explicit(&state->readout_receiving, memory_order_relaxed),
		.voiced = atomic_load_explicit(&state->readout_voiced, memory_order_relaxed),
		.midi = atomic_load_explicit(&state->readout_midi, memory_order_relaxed),
		.level_db = atomic_load_explicit(&state->readout_level_db, memory_order_relaxed),
		.poly = atomic_load_explicit(&state->readout_poly, memory_order_relaxed)
	};
	if (readout.poly)
	{
		const uint32_t lo = atomic_load_explicit(&state->readout_keys_lo, memory_order_relaxed);
		const uint32_t hi = atomic_load_explicit(&state->readout_keys_hi, memory_order_relaxed);
		uint32_t count = atomic_load_explicit(&state->readout_key_count, memory_order_relaxed);
		if (count > 8) count = 8;
		for (uint32_t i = 0; i < count; i++) readout.keys[i] = (uint8_t)((i < 4 ? lo >> (8 * i) : hi >> (8 * (i - 4))) & 0xFFu);
		readout.key_count = (uint8_t)count;
	}
	return readout;
}

void uph_voice_input_shutdown(void)
{
	Uph_VoiceInputState *state = &uph__voice_input_state;
	atomic_store_explicit(&state->enabled, false, memory_order_release);
	if (!state->thread)
		return;

	atomic_store_explicit(&state->stop, true, memory_order_release);
	naui_thread_join(state->thread, NULL);
	state->thread = NULL;
}

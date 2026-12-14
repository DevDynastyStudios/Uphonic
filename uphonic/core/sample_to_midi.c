#define UPH_SAMPLE_TO_MIDI_PEAK 0.9f

typedef struct
{
	Uph_SampleToMidiPending pending;
	Naui_JobHandle job;
	bool submitted;
	atomic_bool cancel;

	float *mono;
	uint64_t frame_count;
	float sample_rate;
	bool layers;

	Uph_AudioNote *notes;
	uint32_t note_count;
	uint32_t layer_count;

	bool follow_tempo;
	double source_bpm;
	double time_scale;
	int32_t transpose;
}
Uph_SampleToMidiJob;

static Naui_List(Uph_SampleToMidiJob *) uph__sample_to_midi_jobs;

static void uph__sample_to_midi_job(void *userdata, char *err_buf, size_t err_size)
{
	Uph_SampleToMidiJob *job = userdata;
	job->note_count = uph_audio_to_midi_detect(job->mono, job->frame_count, job->sample_rate, &job->cancel, &job->notes);
	job->layer_count = 1;
	if (job->note_count == 0)
	{
		snprintf(err_buf, err_size, "no notes detected");
		return;
	}

	if (job->layers && !atomic_load(&job->cancel))
		job->layer_count = uph_audio_to_midi_layers(job->mono, job->frame_count, job->sample_rate, job->notes, job->note_count);
}

static float *uph__sample_to_midi_mixdown(const Uph_Sample *sample, const Uph_SampleData *data)
{
	float *mono = malloc((size_t)data->frame_count * sizeof(float));
	if (!mono)
		return NULL;

	const uint32_t channels = data->channel_type == UPH_SAMPLE_STEREO ? 2 : 1;
	float peak = 0.0f;
	for (uint64_t i = 0; i < data->frame_count; i++)
	{
		const uint64_t source = sample->reversed ? data->frame_count - 1 - i : i;
		float sum = 0.0f;
		for (uint32_t c = 0; c < channels; c++)
			sum += data->frames[source * channels + c];
		mono[i] = sum / (float)channels;
		peak = fmaxf(peak, fabsf(mono[i]));
	}

	if (peak > 0.0f)
	{
		const float gain = UPH_SAMPLE_TO_MIDI_PEAK / peak;
		for (uint64_t i = 0; i < data->frame_count; i++)
			mono[i] *= gain;
	}
	return mono;
}

void uph_sample_to_midi_start(Uph_ResourceIndex sample_index, bool layers)
{
	Uph_Project *project = &uph_state.project;
	if (sample_index >= (Uph_ResourceIndex)naui_list_len(project->samples))
		return;

	const Uph_Sample *sample = &project->samples[sample_index];
	if (sample->data_index >= (Uph_ResourceIndex)naui_list_len(project->sample_data))
		return;

	const Uph_SampleData *data = &project->sample_data[sample->data_index];
	const uint32_t rate = uph_sample_frame_rate();
	if (!data->frames || data->frame_count == 0 || rate == 0)
		return;

	Uph_SampleToMidiJob *job = calloc(1, sizeof(*job));
	if (!job)
		return;

	job->mono = uph__sample_to_midi_mixdown(sample, data);
	if (!job->mono)
	{
		free(job);
		return;
	}

	const double project_bpm = project->bpm > 0.0f ? (double)project->bpm : 120.0;
	const double effective_scale = uph_sample_effective_time_scale(sample, project_bpm);
	double transpose = (double)sample->pitch / 100.0;
	if (sample->mode == UPH_SAMPLE_RESAMPLE && effective_scale > 0.0)
		transpose -= 12.0 * log2(effective_scale);

	job->pending.name = sample->name;
	job->frame_count = data->frame_count;
	job->sample_rate = (float)rate;
	job->layers = layers;
	job->follow_tempo = sample->follow_tempo;
	job->source_bpm = sample->tempo_bpm > 0.0f ? (double)sample->tempo_bpm : project_bpm;
	job->time_scale = sample->time_scale > 0.0f ? (double)sample->time_scale : 1.0;
	job->transpose = (int32_t)lround(transpose);
	atomic_init(&job->cancel, false);

	const Naui_JobSubmitResult result = naui_job_submit(&job->job, uph__sample_to_midi_job, job);
	if (result != NAUI_JOB_SUBMIT_OK)
	{
		char err[128] = {0};
		uph__sample_to_midi_job(job, err, sizeof(err));
		job->job = NAUI_JOB_INVALID;
	}

	job->submitted = true;
	naui_list_push(uph__sample_to_midi_jobs, job);
}

static double uph__sample_to_midi_beat(const Uph_SampleToMidiJob *job, double source_seconds)
{
	if (job->follow_tempo)
		return source_seconds * job->source_bpm * job->time_scale / 60.0;
	return uph_tempo_seconds_to_beat(source_seconds * job->time_scale);
}

static Naui_String uph__sample_to_midi_pattern_name(const Uph_SampleToMidiJob *job, uint32_t layer)
{
	char number[16];
	snprintf(number, sizeof(number), "%u", layer + 1);

	char *text = job->layer_count > 1
		? NAUI_TR_INTRP("sample.convert.layer_name", job->pending.name.data, number)
		: NAUI_TR_INTRP("sample.convert.pattern_name", job->pending.name.data);

	Naui_String name = naui_string_from_cstr(text ? text : job->pending.name.data);
	free(text);
	return name;
}

static void uph__sample_to_midi_apply(const Uph_SampleToMidiJob *job)
{
	if (job->note_count == 0)
	{
		naui_log(NAUI_LOG_WARNING, "Convert to MIDI: no notes detected in '%s'", job->pending.name.data);
		return;
	}

	naui_action_group_start(UPH_ACTION_SAMPLE_TO_MIDI_GROUP);
	for (uint32_t layer = 0; layer < job->layer_count; layer++)
	{
		Uph_ActionPatternImport data = {
			.pattern = { .name = uph__sample_to_midi_pattern_name(job, layer) }
		};

		for (uint32_t i = 0; i < job->note_count; i++)
		{
			const Uph_AudioNote *note = &job->notes[i];
			if (note->layer != layer)
				continue;

			const int32_t key = (int32_t)note->key + job->transpose;
			if (key < 0 || key > 127)
				continue;

			const double start = uph__sample_to_midi_beat(job, note->start_seconds);
			const double end = uph__sample_to_midi_beat(job, note->end_seconds);
			naui_list_push(data.pattern.notes, ((Uph_MidiNote){
				.start_beat = start,
				.length_beats = fmax(end - start, 1e-3),
				.key_number = (uint8_t)key,
				.velocity = note->velocity
			}));
		}

		if (naui_list_len(data.pattern.notes) == 0)
		{
			naui_list_free(data.pattern.notes);
			continue;
		}

		naui_action_execute_stack(UPH_ACTION_PATTERN_IMPORT, data);
	}
	naui_action_group_end();
}

static void uph__sample_to_midi_free(Uph_SampleToMidiJob *job)
{
	free(job->mono);
	free(job->notes);
	free(job);
}

static bool uph__sample_to_midi_finished(Uph_SampleToMidiJob *job)
{
	if (!naui_job_is_valid(job->job))
		return true;
	if (!naui_job_is_done(job->job))
		return false;

	naui_job_release(job->job);
	job->job = NAUI_JOB_INVALID;
	return true;
}

void uph_sample_to_midi_update(void)
{
	for (uint32_t i = 0; i < (uint32_t)naui_list_len(uph__sample_to_midi_jobs);)
	{
		Uph_SampleToMidiJob *job = uph__sample_to_midi_jobs[i];
		if (!uph__sample_to_midi_finished(job))
		{
			i++;
			continue;
		}

		naui_list_remove(uph__sample_to_midi_jobs, i);
		uph__sample_to_midi_apply(job);
		uph__sample_to_midi_free(job);
	}
}

void uph_sample_to_midi_cancel_all(void)
{
	for (uint32_t i = 0; i < (uint32_t)naui_list_len(uph__sample_to_midi_jobs); i++)
	{
		Uph_SampleToMidiJob *job = uph__sample_to_midi_jobs[i];
		atomic_store(&job->cancel, true);
		if (naui_job_is_valid(job->job))
			naui_job_wait(job->job);
		uph__sample_to_midi_free(job);
	}
	naui_list_clear(uph__sample_to_midi_jobs);
}

uint32_t uph_sample_to_midi_pending_count(void)
{
	return (uint32_t)naui_list_len(uph__sample_to_midi_jobs);
}

Uph_SampleToMidiPending *uph_sample_to_midi_pending(uint32_t index)
{
	return index < uph_sample_to_midi_pending_count() ? &uph__sample_to_midi_jobs[index]->pending : NULL;
}

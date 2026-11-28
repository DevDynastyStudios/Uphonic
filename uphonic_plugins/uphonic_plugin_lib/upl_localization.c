#define UPL_LOCALIZATION_FOLDER_NAME	"Localization"
#define UPL_LOCALIZATION_EXTENSION		".lang"
#define UPL_LOCALIZATION_DEFAULT_CODE	"en-US"
#define UPL_LOCALIZATION_MAX_ARG_INDEX	100000
#define UPL_LOCALIZATION_MAX_DEPTH		64
#define UPL_LOCALIZATION_MIN_SLOTS		16

typedef struct
{
	const char *at;
	const char *end;
	char *out;
}
Upl_JsonParser;

#pragma region Json

static void upl__json_skip_space(Upl_JsonParser *parser)
{
	while (parser->at < parser->end && (*parser->at == ' ' || *parser->at == '\t' || *parser->at == '\n' || *parser->at == '\r'))
		parser->at++;
}

static bool upl__json_expect(Upl_JsonParser *parser, char c)
{
	upl__json_skip_space(parser);
	if (parser->at >= parser->end || *parser->at != c)
		return false;

	parser->at++;
	return true;
}

static bool upl__json_peek(Upl_JsonParser *parser, char c)
{
	upl__json_skip_space(parser);
	return parser->at < parser->end && *parser->at == c;
}

static bool upl__json_hex4(Upl_JsonParser *parser, uint32_t *out)
{
	if (parser->end - parser->at < 4)
		return false;

	uint32_t value = 0;
	for (int32_t i = 0; i < 4; i++)
	{
		const char c = *parser->at++;
		value <<= 4;
		if (c >= '0' && c <= '9')
			value |= (uint32_t)(c - '0');
		else if (c >= 'a' && c <= 'f')
			value |= (uint32_t)(c - 'a' + 10);
		else if (c >= 'A' && c <= 'F')
			value |= (uint32_t)(c - 'A' + 10);
		else
			return false;
	}

	*out = value;
	return true;
}

static bool upl__json_escape(Upl_JsonParser *parser, char **out)
{
	if (parser->at >= parser->end)
		return false;

	const char c = *parser->at++;
	char decoded = 0;
	switch (c)
	{
		case '"': decoded = '"'; break;
		case '\\': decoded = '\\'; break;
		case '/': decoded = '/'; break;
		case 'b': decoded = '\b'; break;
		case 'f': decoded = '\f'; break;
		case 'n': decoded = '\n'; break;
		case 'r': decoded = '\r'; break;
		case 't': decoded = '\t'; break;
		case 'u':
		{
			uint32_t codepoint;
			if (!upl__json_hex4(parser, &codepoint))
				return false;

			if (codepoint >= 0xD800 && codepoint <= 0xDBFF)
			{
				uint32_t low;
				if (parser->end - parser->at < 6 || parser->at[0] != '\\' || parser->at[1] != 'u')
					return false;

				parser->at += 2;
				if (!upl__json_hex4(parser, &low) || low < 0xDC00 || low > 0xDFFF)
					return false;

				codepoint = 0x10000 + ((codepoint - 0xD800) << 10) + (low - 0xDC00);
			}

			*out += upl_utf8_encode_or_replace(codepoint, *out);
			return true;
		}
		default:
			return false;
	}

	*(*out)++ = decoded;
	return true;
}

static bool upl__json_string(Upl_JsonParser *parser, char **out_string)
{
	if (!upl__json_expect(parser, '"'))
		return false;

	char *start = parser->out;
	char *out = start;
	while (parser->at < parser->end)
	{
		const char c = *parser->at++;
		if (c == '"')
		{
			*out = '\0';
			parser->out = out + 1;
			*out_string = start;
			return true;
		}

		if ((unsigned char)c < 0x20)
			return false;

		if (c != '\\')
		{
			*out++ = c;
			continue;
		}

		if (!upl__json_escape(parser, &out))
			return false;
	}

	return false;
}

static bool upl__json_skip_value(Upl_JsonParser *parser, int32_t depth)
{
	if (depth > UPL_LOCALIZATION_MAX_DEPTH)
		return false;

	upl__json_skip_space(parser);
	if (parser->at >= parser->end)
		return false;

	char *saved = parser->out;
	const char c = *parser->at;
	if (c == '"')
	{
		char *string;
		const bool ok = upl__json_string(parser, &string);
		parser->out = saved;
		return ok;
	}

	if (c == '{' || c == '[')
	{
		const char close = c == '{' ? '}' : ']';
		parser->at++;
		if (upl__json_expect(parser, close))
			return true;

		do
		{
			char *key;
			const bool ok = c != '{' || (upl__json_string(parser, &key) && upl__json_expect(parser, ':'));
			parser->out = saved;
			if (!ok || !upl__json_skip_value(parser, depth + 1))
				return false;
		}
		while (upl__json_expect(parser, ','));

		return upl__json_expect(parser, close);
	}

	const char *start = parser->at;
	while (parser->at < parser->end && (*parser->at == '-' || *parser->at == '+' || *parser->at == '.' || isalnum((unsigned char)*parser->at)))
		parser->at++;

	return parser->at > start;
}

#pragma endregion

#pragma region Static Helpers

static uint32_t upl__localization_hash(const char *key)
{
	uint32_t hash = 2166136261u;
	for (const unsigned char *c = (const unsigned char *)key; *c; c++)
		hash = (hash ^ *c) * 16777619u;

	return hash;
}

static uint32_t *upl__localization_slot(const Upl_Language *language, const char *key, uint32_t hash)
{
	const uint32_t mask = language->slot_count - 1;
	for (uint32_t i = hash & mask;; i = (i + 1) & mask)
	{
		uint32_t *slot = &language->slots[i];
		if (*slot == 0)
			return slot;

		const Upl_LanguageEntry *entry = &language->entries[*slot - 1];
		if (entry->hash == hash && strcmp(entry->key, key) == 0)
			return slot;
	}
}

static const Upl_LanguageEntry *upl__localization_entry(const Upl_Language *language, const char *key)
{
	if (!language || !key || !language->slot_count)
		return NULL;

	const uint32_t slot = *upl__localization_slot(language, key, upl__localization_hash(key));
	return slot ? &language->entries[slot - 1] : NULL;
}

static bool upl__localization_index(Upl_Language *language)
{
	uint32_t slot_count = UPL_LOCALIZATION_MIN_SLOTS;
	while (slot_count < language->entry_count * 2)
		slot_count <<= 1;

	language->slots = (uint32_t *)calloc(slot_count, sizeof(uint32_t));
	if (!language->slots)
		return false;

	language->slot_count = slot_count;

	uint32_t kept = 0;
	for (uint32_t i = 0; i < language->entry_count; i++)
	{
		const Upl_LanguageEntry entry = language->entries[i];
		uint32_t *slot = upl__localization_slot(language, entry.key, entry.hash);
		if (*slot)
		{
			language->entries[*slot - 1] = entry;
			continue;
		}

		language->entries[kept] = entry;
		*slot = ++kept;
	}

	language->entry_count = kept;
	return true;
}

static bool upl__localization_push(Upl_Language *language, uint32_t *capacity, const char *key, const char *value)
{
	if (language->entry_count == *capacity)
	{
		const uint32_t grown = *capacity ? *capacity * 2 : 64;
		Upl_LanguageEntry *entries = (Upl_LanguageEntry *)realloc(language->entries, grown * sizeof(Upl_LanguageEntry));
		if (!entries)
			return false;

		language->entries = entries;
		*capacity = grown;
	}

	const bool is_interpolated = value[0] == '$';
	language->entries[language->entry_count++] = (Upl_LanguageEntry) {
		.key = key,
		.value = is_interpolated ? value + 1 : value,
		.hash = upl__localization_hash(key),
		.is_interpolated = is_interpolated
	};

	return true;
}

static bool upl__localization_parse_meta(Upl_JsonParser *parser, Upl_LanguageMeta *meta)
{
	if (!upl__json_peek(parser, '{'))
		return upl__json_skip_value(parser, 1);

	parser->at++;
	if (upl__json_expect(parser, '}'))
		return true;

	do
	{
		char *saved = parser->out;
		char *key;
		char *value;
		if (!upl__json_string(parser, &key) || !upl__json_expect(parser, ':'))
			return false;

		if (!upl__json_peek(parser, '"'))
		{
			parser->out = saved;
			if (!upl__json_skip_value(parser, 2))
				return false;

			continue;
		}

		if (!upl__json_string(parser, &value))
			return false;

		if (strcmp(key, "language") == 0)
			upl_localization_split_locale(value, &meta->language_code, &meta->region_code);
		else if (strcmp(key, "direction") == 0)
			meta->text_direction = strcmp(value, "rtl") == 0 ? UPL_TEXT_RTL : UPL_TEXT_LTR;
		else if (strcmp(key, "name") == 0)
			meta->display_name = upl_string_from_cstr(value);

		parser->out = saved;
	}
	while (upl__json_expect(parser, ','));

	return upl__json_expect(parser, '}');
}

static bool upl__localization_parse(Upl_Language *language, Upl_JsonParser *parser)
{
	uint32_t capacity = 0;
	if (!upl__json_expect(parser, '{'))
		return false;

	if (!upl__json_expect(parser, '}'))
	{
		do
		{
			char *saved = parser->out;
			char *key;
			char *value;
			if (!upl__json_string(parser, &key) || !upl__json_expect(parser, ':'))
				return false;

			if (strcmp(key, "_meta") == 0 || !upl__json_peek(parser, '"'))
			{
				parser->out = saved;
				const bool ok = strcmp(key, "_meta") == 0 ? upl__localization_parse_meta(parser, &language->meta) : upl__json_skip_value(parser, 1);
				if (!ok)
					return false;

				continue;
			}

			if (!upl__json_string(parser, &value) || !upl__localization_push(language, &capacity, key, value))
				return false;
		}
		while (upl__json_expect(parser, ','));

		if (!upl__json_expect(parser, '}'))
			return false;
	}

	upl__json_skip_space(parser);
	return parser->at == parser->end;
}

static bool upl__localization_load_memory(const char *json, size_t length, Upl_Language *out_language)
{
	if (length >= 3 && (unsigned char)json[0] == 0xEF && (unsigned char)json[1] == 0xBB && (unsigned char)json[2] == 0xBF)
	{
		json += 3;
		length -= 3;
	}

	out_language->storage = (char *)malloc(length + 1);
	if (!out_language->storage)
		return false;

	Upl_JsonParser parser = {
		.at = json,
		.end = json + length,
		.out = out_language->storage
	};

	return upl__localization_parse(out_language, &parser) && upl__localization_index(out_language);
}

static char *upl__localization_read_file(const char *path, size_t *out_size)
{
	FILE *file = upl__file_open(path);
	if (!file)
		return NULL;

	char *data = NULL;
	long size = -1;
	if (fseek(file, 0, SEEK_END) == 0)
		size = ftell(file);

	if (size >= 0 && fseek(file, 0, SEEK_SET) == 0)
		data = (char *)malloc((size_t)size + 1);

	if (data && fread(data, 1, (size_t)size, file) != (size_t)size)
	{
		free(data);
		data = NULL;
	}

	fclose(file);
	*out_size = data ? (size_t)size : 0;
	return data;
}

static bool upl__localization_folder(Upl_Plugin *plugin, char *out, size_t size)
{
	const char *data_path = upl_data_path(plugin);
	if (!data_path)
		return false;

	const int written = snprintf(out, size, "%s/%s", data_path, UPL_LOCALIZATION_FOLDER_NAME);
	return written > 0 && (size_t)written < size;
}

static void upl__localization_install(Upl_Plugin *plugin, Upl_Language *incoming)
{
	Upl_Localization *state = &plugin->localization;
	if (state->retired_loaded)
		upl_localization_free(&state->retired_language);

	state->retired_loaded = state->current_loaded;
	if (state->current_loaded)
		state->retired_language = state->current_language;

	state->current_language = *incoming;
	state->current_loaded = true;
	*incoming = (Upl_Language) { 0 };
	upl__gui_mark_dirty(plugin);
}

static void upl__localization_meta_add(void *user_data, const char *name)
{
	Upl_Plugin *plugin = (Upl_Plugin *)user_data;
	Upl_Localization *state = &plugin->localization;
	const size_t length = strlen(name);
	const size_t extension = strlen(UPL_LOCALIZATION_EXTENSION);
	if (length <= extension || strcmp(name + length - extension, UPL_LOCALIZATION_EXTENSION) != 0)
		return;

	char folder[UPL_PATH_SIZE];
	char path[UPL_PATH_SIZE];
	Upl_Language language;
	if (!upl__localization_folder(plugin, folder, sizeof(folder)) || snprintf(path, sizeof(path), "%s/%s", folder, name) >= (int)sizeof(path) || !upl_localization_load_file(path, &language))
		return;

	Upl_LanguageMeta *meta = (Upl_LanguageMeta *)realloc(state->meta_cache, (state->meta_count + 1) * sizeof(Upl_LanguageMeta));
	if (meta)
	{
		state->meta_cache = meta;
		state->meta_cache[state->meta_count++] = language.meta;
	}

	upl_localization_free(&language);
}

static void upl__localization_init(Upl_Plugin *plugin)
{
	if (upl_data_path(plugin))
		upl_localization_set_current(plugin, UPL_LOCALIZATION_DEFAULT_CODE);
}

static void upl__localization_shutdown(Upl_Plugin *plugin)
{
	Upl_Localization *state = &plugin->localization;
	if (state->current_loaded)
		upl_localization_free(&state->current_language);

	if (state->retired_loaded)
		upl_localization_free(&state->retired_language);

	free(state->meta_cache);
	*state = (Upl_Localization) { 0 };
}

#pragma endregion

#pragma region Public API

bool upl_localization_load_file(const char *path, Upl_Language *out_language)
{
	if (!out_language)
		return false;

	*out_language = (Upl_Language) { 0 };
	size_t size = 0;
	char *data = path ? upl__localization_read_file(path, &size) : NULL;
	if (!data)
		return false;

	const bool ok = upl__localization_load_memory(data, size, out_language);
	free(data);
	if (!ok)
	{
		upl_localization_free(out_language);
		return false;
	}

	const char *name = path;
	for (const char *c = path; *c; c++)
	{
		if (*c == '/' || *c == '\\')
			name = c + 1;
	}

	out_language->meta.filename = upl_string_from_cstr(name);
	if (upl_string_is_empty(out_language->meta.language_code))
	{
		const char *dot = strrchr(name, '.');
		const Upl_String stem = upl_view_to_string((Upl_StringView) { (char *)name, dot ? (size_t)(dot - name) : strlen(name) });
		upl_localization_split_locale(stem.data, &out_language->meta.language_code, &out_language->meta.region_code);
	}

	return true;
}

bool upl_localization_load(Upl_Plugin *plugin, const char *language_code, Upl_Language *out_language)
{
	if (!out_language)
		return false;

	*out_language = (Upl_Language) { 0 };
	char folder[UPL_PATH_SIZE];
	char path[UPL_PATH_SIZE];
	if (!language_code || !language_code[0] || !upl__localization_folder(plugin, folder, sizeof(folder)))
		return false;

	const int written = snprintf(path, sizeof(path), "%s/%s%s", folder, language_code, UPL_LOCALIZATION_EXTENSION);
	return written > 0 && (size_t)written < sizeof(path) && upl_localization_load_file(path, out_language);
}

bool upl_localization_set_current(Upl_Plugin *plugin, const char *language_code)
{
	if (!plugin)
		return false;

	Upl_Language language;
	if (!upl_localization_load(plugin, language_code, &language))
	{
		if (language_code && strcmp(language_code, UPL_LOCALIZATION_DEFAULT_CODE) == 0)
			return false;

		if (!upl_localization_load(plugin, UPL_LOCALIZATION_DEFAULT_CODE, &language))
			return false;
	}

	upl__localization_install(plugin, &language);
	return true;
}

void upl_localization_set_current_lang(Upl_Plugin *plugin, Upl_Language *language)
{
	if (plugin && language)
		upl__localization_install(plugin, language);
}

Upl_Language *upl_localization_get_current(Upl_Plugin *plugin)
{
	return plugin && plugin->localization.current_loaded ? &plugin->localization.current_language : NULL;
}

void upl_localization_reload_meta_cache(Upl_Plugin *plugin)
{
	if (!plugin)
		return;

	Upl_Localization *state = &plugin->localization;
	free(state->meta_cache);
	state->meta_cache = NULL;
	state->meta_count = 0;
	state->meta_cache_init = true;

	char folder[UPL_PATH_SIZE];
	if (upl__localization_folder(plugin, folder, sizeof(folder)))
		upl__directory_each(folder, upl__localization_meta_add, plugin);
}

const Upl_LanguageMeta *upl_localization_get_languages(Upl_Plugin *plugin, uint32_t *out_count)
{
	if (out_count)
		*out_count = 0;

	if (!plugin)
		return NULL;

	if (!plugin->localization.meta_cache_init)
		upl_localization_reload_meta_cache(plugin);

	if (out_count)
		*out_count = plugin->localization.meta_count;

	return plugin->localization.meta_cache;
}

void upl_localization_split_locale(const char *code, Upl_String *out_lang, Upl_String *out_region)
{
	*out_lang = (Upl_String) { 0 };
	*out_region = (Upl_String) { 0 };
	if (!code || !code[0])
		return;

	Upl_StringView parts[2];
	const size_t count = upl_string_view_split((Upl_StringView) { (char *)code, strlen(code) }, '-', parts, 2);
	if (count >= 1)
		*out_lang = upl_view_to_string(parts[0]);

	if (count >= 2)
		*out_region = upl_view_to_string(parts[1]);
}

const char *upl_localization_get(const Upl_Language *language, const char *key)
{
	const Upl_LanguageEntry *entry = upl__localization_entry(language, key);
	return entry ? entry->value : key;
}

Upl_String upl_localization_format(const Upl_Language *language, const char *key, const char *const *args, uint32_t arg_count)
{
	const Upl_LanguageEntry *entry = upl__localization_entry(language, key);
	if (!entry || !entry->is_interpolated)
		return upl_string_from_cstr(entry ? entry->value : key);

	Upl_String result = { 0 };
	const char *src = entry->value;
	const size_t src_length = strlen(src);
	size_t i = 0;
	while (i < src_length)
	{
		if (src[i] == '{')
		{
			size_t end = i + 1;
			size_t index = 0;
			while (end < src_length && src[end] >= '0' && src[end] <= '9' && index < UPL_LOCALIZATION_MAX_ARG_INDEX)
			{
				index = index * 10 + (size_t)(src[end] - '0');
				end++;
			}

			if (end > i + 1 && end < src_length && src[end] == '}')
			{
				if (args && index < arg_count && args[index])
					upl_string_append_cstr(&result, args[index]);
				else
					upl_string_append_view(&result, (Upl_StringView) { (char *)src + i, end - i + 1 });

				i = end + 1;
				continue;
			}
		}

		size_t next = i + 1;
		while (next < src_length && src[next] != '{')
			next++;

		upl_string_append_view(&result, (Upl_StringView) { (char *)src + i, next - i });
		i = next;
	}

	return result;
}

void upl_localization_free(Upl_Language *language)
{
	if (!language)
		return;

	free(language->entries);
	free(language->slots);
	free(language->storage);
	*language = (Upl_Language) { 0 };
}

#pragma endregion

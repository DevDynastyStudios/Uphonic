#define UPL_LANGUAGE_MAX_ARG_INDEX 100000

#pragma region Language

const char *upl_tr(const Upl_Language *language, uint32_t id)
{
	for (; language; language = language->fallback)
	{
		if (id < language->string_count && language->strings[id])
			return language->strings[id];
	}

	return "";
}

Upl_String upl_tr_format(const Upl_Language *language, uint32_t id, const char *const *args, uint32_t arg_count)
{
	Upl_String result = { 0 };
	const char *src = upl_tr(language, id);
	const size_t src_length = strlen(src);
	size_t i = 0;
	while (i < src_length)
	{
		if (src[i] == '{')
		{
			size_t end = i + 1;
			size_t index = 0;
			while (end < src_length && src[end] >= '0' && src[end] <= '9' && index < UPL_LANGUAGE_MAX_ARG_INDEX)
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

const Upl_Language *upl_language_find(const Upl_Language *const *languages, uint32_t count, const char *code)
{
	if (!languages || !code)
		return NULL;

	for (uint32_t i = 0; i < count; i++)
	{
		if (languages[i] && languages[i]->code && upl_string_view_equals_cstr((Upl_StringView) { (char *)code, strlen(code) }, languages[i]->code, false))
			return languages[i];
	}

	Upl_String wanted, region;
	upl_locale_split(code, &wanted, &region);
	for (uint32_t i = 0; i < count; i++)
	{
		if (!languages[i] || !languages[i]->code)
			continue;

		Upl_String candidate;
		upl_locale_split(languages[i]->code, &candidate, &region);
		if (upl_strings_equal(candidate, wanted, false))
			return languages[i];
	}

	return NULL;
}

void upl_locale_split(const char *code, Upl_String *out_language, Upl_String *out_region)
{
	*out_language = (Upl_String) { 0 };
	*out_region = (Upl_String) { 0 };
	if (!code || !code[0])
		return;

	Upl_StringView parts[2];
	const size_t count = upl_string_view_split((Upl_StringView) { (char *)code, strlen(code) }, '-', parts, 2);
	if (count >= 1)
		*out_language = upl_view_to_string(parts[0]);

	if (count >= 2)
		*out_region = upl_view_to_string(parts[1]);
}

#pragma endregion

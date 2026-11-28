static char upl__tolower(char c)
{
	return (char)tolower((unsigned char)c);
}

size_t upl_utf8_clip_length(const char *s, size_t len, size_t max)
{
	if (len <= max)
		return len;

	size_t n = max;
	while (n > 0 && ((unsigned char)s[n] & 0xC0) == 0x80)
		--n;

	return n;
}

size_t upl_utf8_next(const char *s, size_t len, uint32_t *out_codepoint)
{
	if (!s || len == 0)
		return 0;

	const unsigned char c0 = (unsigned char)s[0];
	uint32_t code_point;
	uint32_t min_code_point;
	size_t need;

	if (c0 < 0x80)
	{
		if (out_codepoint) *out_codepoint = c0;
		return 1;
	}
	else if (c0 < 0xC2) return 0;
	else if (c0 < 0xE0) { need = 2; code_point = c0 & 0x1F; min_code_point = 0x80; }
	else if (c0 < 0xF0) { need = 3; code_point = c0 & 0x0F; min_code_point = 0x800; }
	else if (c0 < 0xF5) { need = 4; code_point = c0 & 0x07; min_code_point = 0x10000; }
	else return 0;

	if (len < need)
		return 0;

	for (size_t i = 1; i < need; ++i)
	{
		const unsigned char ci = (unsigned char)s[i];
		if ((ci & 0xC0) != 0x80)
			return 0;

		code_point = (code_point << 6) | (ci & 0x3F);
	}

	if (code_point < min_code_point || code_point > 0x10FFFF || (code_point >= 0xD800 && code_point <= 0xDFFF))
		return 0;

	if (out_codepoint)
		*out_codepoint = code_point;

	return need;
}

bool upl_utf8_is_valid(const char *s, size_t len)
{
	size_t i = 0;
	while (i < len)
	{
		const size_t n = upl_utf8_next(s + i, len - i, NULL);
		if (n == 0)
			return false;

		i += n;
	}

	return true;
}

size_t upl_utf8_decode(const char *s, size_t len, uint32_t *out_codepoint)
{
	if (!s || len == 0)
		return 0;

	const size_t n = upl_utf8_next(s, len, out_codepoint);
	if (n > 0)
		return n;

	if (out_codepoint)
		*out_codepoint = 0xFFFD;

	return 1;
}

size_t upl_utf8_encode(uint32_t codepoint, char out[4])
{
	if (codepoint < 0x80)
	{
		out[0] = (char)codepoint;
		return 1;
	}

	if (codepoint < 0x800)
	{
		out[0] = (char)(0xC0 | (codepoint >> 6));
		out[1] = (char)(0x80 | (codepoint & 0x3F));
		return 2;
	}

	if (codepoint >= 0xD800 && codepoint <= 0xDFFF)
		return 0;

	if (codepoint < 0x10000)
	{
		out[0] = (char)(0xE0 | (codepoint >> 12));
		out[1] = (char)(0x80 | ((codepoint >> 6) & 0x3F));
		out[2] = (char)(0x80 | (codepoint & 0x3F));
		return 3;
	}

	if (codepoint < 0x110000)
	{
		out[0] = (char)(0xF0 | (codepoint >> 18));
		out[1] = (char)(0x80 | ((codepoint >> 12) & 0x3F));
		out[2] = (char)(0x80 | ((codepoint >> 6) & 0x3F));
		out[3] = (char)(0x80 | (codepoint & 0x3F));
		return 4;
	}

	return 0;
}

size_t upl_utf8_encode_or_replace(uint32_t codepoint, char out[4])
{
	const size_t n = upl_utf8_encode(codepoint, out);
	return n ? n : upl_utf8_encode(0xFFFD, out);
}

bool upl_string_is_char_boundary(const Upl_String *str, size_t index)
{
	if (index >= str->length)
		return index == str->length;

	return !upl_utf8_is_continuation(str->data[index]);
}

size_t upl_string_prev_char(const Upl_String *str, size_t index)
{
	if (index == 0)
		return 0;

	if (index > str->length)
		index = str->length;

	size_t i = index - 1;
	while (i > 0 && upl_utf8_is_continuation(str->data[i]))
		--i;

	return i;
}

size_t upl_string_next_char(const Upl_String *str, size_t index)
{
	if (index >= str->length)
		return str->length;

	size_t i = index + 1;
	while (i < str->length && upl_utf8_is_continuation(str->data[i]))
		++i;

	return i;
}

size_t upl_string_insert_codepoint(Upl_String *dest, size_t index, uint32_t codepoint)
{
	if (!dest || index > dest->length)
		return 0;

	char bytes[4];
	const size_t count = upl_utf8_encode(codepoint, bytes);
	if (count == 0 || dest->length + count > UPL_STRING_MAX_SIZE - 1)
		return 0;

	memmove(&dest->data[index + count], &dest->data[index], dest->length - index);
	memcpy(&dest->data[index], bytes, count);
	dest->length += count;
	dest->data[dest->length] = '\0';

	return count;
}

bool upl_string_append_codepoint(Upl_String *dest, uint32_t codepoint)
{
	return dest && upl_string_insert_codepoint(dest, dest->length, codepoint) > 0;
}

static int upl__char_eq(char a, char b, bool case_sensitive)
{
	if (case_sensitive)
		return a == b;
	return upl__tolower(a) == upl__tolower(b);
}

static size_t upl__clamp_start_len(size_t total_len, size_t start, size_t len, size_t *out_start)
{
	if (start > total_len)
		start = total_len;

	size_t max_len = total_len - start;
	if (len > max_len)
		len = max_len;

	*out_start = start;
	return len;
}

Upl_String upl_string_from_cstr(const char *cstr)
{
	Upl_String result = { 0 };

	if (!cstr)
		return result;

	size_t src_len = strlen(cstr);
	size_t copy_len = upl_utf8_clip_length(cstr, src_len, UPL_STRING_MAX_SIZE - 1);

	memcpy(result.data, cstr, copy_len);
	result.length = copy_len;

	return result;
}

Upl_StringView upl_string_to_view(const Upl_String *str)
{
	Upl_StringView view;

	if (!str)
	{
		view.data = NULL;
		view.length = 0;
		return view;
	}

	view.data = (char *)str->data;
	view.length = str->length;
	return view;
}

Upl_String upl_view_to_string(Upl_StringView view)
{
	Upl_String result;
	result.length = 0;
	result.data[0] = '\0';

	if (!view.data || view.length == 0)
		return result;

	size_t copy_len = upl_utf8_clip_length(view.data, view.length, UPL_STRING_MAX_SIZE - 1);

	memcpy(result.data, view.data, copy_len);
	result.data[copy_len] = '\0';
	result.length = copy_len;

	return result;
}

Upl_StringView upl_sub_string(const Upl_String *str, size_t start, size_t len)
{
	Upl_StringView view;

	if (!str)
	{
		view.data = NULL;
		view.length = 0;
		return view;
	}

	size_t clamped_start = 0;
	size_t clamped_len = upl__clamp_start_len(str->length, start, len, &clamped_start);

	view.data = (char *)str->data + clamped_start;
	view.length = clamped_len;
	return view;
}

Upl_StringView upl_sub_string_view(Upl_StringView src, size_t start, size_t len)
{
	Upl_StringView view;
	size_t clamped_start = 0;
	size_t clamped_len = upl__clamp_start_len(src.length, start, len, &clamped_start);

	view.data = src.data ? src.data + clamped_start : NULL;
	view.length = clamped_len;
	return view;
}

uint32_t upl_string_pop(Upl_String *dest)
{
	if (!dest || !dest->length)
		return 0;

	const size_t start = upl_string_prev_char(dest, dest->length);
	uint32_t codepoint = 0;
	upl_utf8_decode(dest->data + start, dest->length - start, &codepoint);

	dest->length = start;
	dest->data[dest->length] = '\0';

	return codepoint;
}

void upl_string_copy(Upl_String *dest, const Upl_String src)
{
	upl_string_copy_view(dest, upl_string_to_view(&src));
}

void upl_string_copy_view(Upl_String *dest, const Upl_StringView src)
{
	if (!dest)
		return;

	const size_t copy_len = src.data ? upl_utf8_clip_length(src.data, src.length, UPL_STRING_MAX_SIZE - 1) : 0;

	memmove(dest->data, src.data, copy_len);
	dest->data[copy_len] = '\0';
	dest->length = copy_len;
}

void upl_string_append_view(Upl_String *dest, Upl_StringView view)
{
	if (!dest || !view.data || view.length == 0)
		return;

	size_t space_left = (UPL_STRING_MAX_SIZE - 1) - dest->length;
	size_t copy_len = upl_utf8_clip_length(view.data, view.length, space_left);

	if (copy_len == 0)
		return;

	memcpy(dest->data + dest->length, view.data, copy_len);
	dest->length += copy_len;
	dest->data[dest->length] = '\0';
}

void upl_string_remove(Upl_String *dest, size_t index, size_t size)
{
	if (!dest || index > dest->length || size > dest->length - index)
		return;

	memmove(&dest->data[index], &dest->data[index + size], dest->length - index - size + 1);
	dest->length -= size;
}

void upl_string_append(Upl_String *dest, Upl_String str)
{
	upl_string_append_view(dest, upl_string_to_view(&str));
}

void upl_string_append_cstr(Upl_String *dest, const char *cstr)
{
	if (!dest || !cstr)
		return;

	Upl_StringView view;
	view.data = (char *)cstr;
	view.length = strlen(cstr);
	upl_string_append_view(dest, view);
}

void upl_string_append_char(Upl_String *dest, char ch)
{
	if (!dest)
		return;

	if (dest->length >= UPL_STRING_MAX_SIZE - 1)
		return;

	dest->data[dest->length] = ch;
	dest->length += 1;
	dest->data[dest->length] = '\0';
}

void upl_string_append_char_at(Upl_String *dest, char ch, size_t index)
{
	if (!dest || dest->length >= UPL_STRING_MAX_SIZE - 1 || index > dest->length)
		return;

	memmove(&dest->data[index + 1], &dest->data[index], dest->length - index + 1);
	dest->data[index] = ch;
	dest->length++;
}

size_t upl_string_view_find(Upl_StringView haystack, Upl_StringView needle, bool case_sensitive)
{
	if (!haystack.data || !needle.data)
		return UPL_STRING_NOT_FOUND;

	if (needle.length == 0)
		return 0;

	if (needle.length > haystack.length)
		return UPL_STRING_NOT_FOUND;

	size_t last_start = haystack.length - needle.length;
	for (size_t i = 0; i <= last_start; ++i)
	{
		size_t j = 0;
		for (; j < needle.length; ++j)
		{
			if (!upl__char_eq(haystack.data[i + j], needle.data[j], case_sensitive))
				break;
		}
		if (j == needle.length)
			return i;
	}

	return UPL_STRING_NOT_FOUND;
}

size_t upl_string_find(Upl_String haystack, Upl_String needle, bool case_sensitive)
{
	return upl_string_view_find(upl_string_to_view(&haystack), upl_string_to_view(&needle), case_sensitive);
}

bool upl_string_view_contains(Upl_StringView haystack, Upl_StringView needle, bool case_sensitive)
{
	return upl_string_view_find(haystack, needle, case_sensitive) != UPL_STRING_NOT_FOUND;
}

bool upl_string_contains(Upl_String haystack, Upl_String needle, bool case_sensitive)
{
	return upl_string_view_contains(upl_string_to_view(&haystack), upl_string_to_view(&needle), case_sensitive);
}

bool upl_string_views_equal(Upl_StringView view1, Upl_StringView view2, bool case_sensitive)
{
	if (view1.length != view2.length)
		return false;

	for (size_t i = 0; i < view1.length; ++i)
	{
		if (!upl__char_eq(view1.data[i], view2.data[i], case_sensitive))
			return false;
	}

	return true;
}

bool upl_strings_equal(Upl_String str1, Upl_String str2, bool case_sensitive)
{
	return upl_string_views_equal(upl_string_to_view(&str1), upl_string_to_view(&str2), case_sensitive);
}

bool upl_string_view_equals_cstr(Upl_StringView view, const char *cstr, bool case_sensitive)
{
	if (!cstr)
		return view.data == NULL && view.length == 0;

	Upl_StringView cstr_view;
	cstr_view.data = (char *)cstr;
	cstr_view.length = strlen(cstr);

	return upl_string_views_equal(view, cstr_view, case_sensitive);
}

bool upl_string_equals_cstr(Upl_String str, const char *cstr, bool case_sensitive)
{
	return upl_string_view_equals_cstr(upl_string_to_view(&str), cstr, case_sensitive);
}

static bool upl__is_space(char c)
{
	return isspace((unsigned char)c) != 0;
}

Upl_StringView upl_string_view_trim_left(Upl_StringView view)
{
	size_t start = 0;
	while (start < view.length && upl__is_space(view.data[start]))
		++start;

	Upl_StringView result;
	result.data = view.data ? view.data + start : NULL;
	result.length = view.length - start;
	return result;
}

Upl_StringView upl_string_view_trim_right(Upl_StringView view)
{
	size_t end = view.length;
	while (end > 0 && upl__is_space(view.data[end - 1]))
		--end;

	Upl_StringView result;
	result.data = view.data;
	result.length = end;
	return result;
}

Upl_StringView upl_string_view_trim(Upl_StringView view)
{
	return upl_string_view_trim_right(upl_string_view_trim_left(view));
}

Upl_String upl_string_trim(Upl_String str)
{
	Upl_StringView trimmed = upl_string_view_trim(upl_string_to_view(&str));
	return upl_view_to_string(trimmed);
}

void upl_string_to_lower_inplace(Upl_String *str)
{
	if (!str)
		return;

	for (size_t i = 0; i < str->length; ++i)
		str->data[i] = (char)tolower((unsigned char)str->data[i]);
}

void upl_string_to_upper_inplace(Upl_String *str)
{
	if (!str)
		return;

	for (size_t i = 0; i < str->length; ++i)
		str->data[i] = (char)toupper((unsigned char)str->data[i]);
}

Upl_String upl_string_to_lower(Upl_String str)
{
	Upl_String result = str;
	upl_string_to_lower_inplace(&result);
	return result;
}

Upl_String upl_string_to_upper(Upl_String str)
{
	Upl_String result = str;
	upl_string_to_upper_inplace(&result);
	return result;
}

size_t upl_string_view_split(Upl_StringView view, char delim, Upl_StringView *out_parts, size_t max_parts)
{
	if (!out_parts || max_parts == 0)
		return 0;

	if (!view.data || view.length == 0)
	{
		out_parts[0].data = view.data;
		out_parts[0].length = 0;
		return 1;
	}

	size_t part_count = 0;
	size_t segment_start = 0;

	for (size_t i = 0; i < view.length; ++i)
	{
		if (part_count + 1 >= max_parts)
			break;

		if (view.data[i] == delim)
		{
			out_parts[part_count].data = view.data + segment_start;
			out_parts[part_count].length = i - segment_start;
			++part_count;
			segment_start = i + 1;
		}
	}

	out_parts[part_count].data = view.data + segment_start;
	out_parts[part_count].length = view.length - segment_start;
	++part_count;

	return part_count;
}

size_t upl_string_split(const Upl_String *str, char delim, Upl_StringView *out_parts, size_t max_parts)
{
	return upl_string_view_split(upl_string_to_view(str), delim, out_parts, max_parts);
}

Upl_String upl_string_replace(Upl_String str, Upl_String find, Upl_String replace, bool case_sensitive)
{
	Upl_String result;
	result.length = 0;
	result.data[0] = '\0';

	Upl_StringView src_view = upl_string_to_view(&str);
	Upl_StringView find_view = upl_string_to_view(&find);

	if (find.length == 0)
	{
		upl_string_copy(&result, str);
		return result;
	}

	size_t pos = 0;
	while (pos <= src_view.length)
	{
		Upl_StringView remaining;
		remaining.data = src_view.data + pos;
		remaining.length = src_view.length - pos;

		size_t found = upl_string_view_find(remaining, find_view, case_sensitive);

		if (found == UPL_STRING_NOT_FOUND)
		{
			upl_string_append_view(&result, remaining);
			break;
		}

		Upl_StringView before;
		before.data = remaining.data;
		before.length = found;
		upl_string_append_view(&result, before);

		upl_string_append(&result, replace);

		pos += found + find.length;
	}

	return result;
}

bool upl_string_view_starts_with(Upl_StringView view, Upl_StringView prefix, bool case_sensitive)
{
	if (prefix.length > view.length)
		return false;

	Upl_StringView head;
	head.data = view.data;
	head.length = prefix.length;

	return upl_string_views_equal(head, prefix, case_sensitive);
}

bool upl_string_view_ends_with(Upl_StringView view, Upl_StringView suffix, bool case_sensitive)
{
	if (suffix.length > view.length)
		return false;

	Upl_StringView tail;
	tail.data = view.data + (view.length - suffix.length);
	tail.length = suffix.length;

	return upl_string_views_equal(tail, suffix, case_sensitive);
}

bool upl_string_starts_with(Upl_String str, Upl_String prefix, bool case_sensitive)
{
	return upl_string_view_starts_with(upl_string_to_view(&str), upl_string_to_view(&prefix), case_sensitive);
}

bool upl_string_ends_with(Upl_String str, Upl_String suffix, bool case_sensitive)
{
	return upl_string_view_ends_with(upl_string_to_view(&str), upl_string_to_view(&suffix), case_sensitive);
}

bool upl_string_is_empty(Upl_String str)
{
	return str.length == 0;
}

bool upl_string_view_is_empty(Upl_StringView view)
{
	return view.length == 0;
}

Upl_String upl_string_format(const char *fmt, ...)
{
	Upl_String result = { 0 };

	va_list ap;
	va_start(ap, fmt);
	int written = vsnprintf(result.data, UPL_STRING_MAX_SIZE, fmt, ap);
	va_end(ap);

	if (written > 0)
	{
		result.length = upl_utf8_clip_length(result.data, (size_t)written, UPL_STRING_MAX_SIZE - 1);
		result.data[result.length] = '\0';
	}

	return result;
}


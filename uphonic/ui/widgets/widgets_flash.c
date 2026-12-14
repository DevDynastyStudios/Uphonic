#define UPH_UI_FLASH_DURATION 1.2f
#define UPH_UI_FLASH_PULSES 3.0f
#define UPH_UI_FLASH_MAX_IDS 64

static struct
{
	Leaf_ID ids[UPH_UI_FLASH_MAX_IDS];
	uint32_t count;
	float start;
	bool active;
}
uph__ui_flash_state;

void uph_ui_flash_many(const Leaf_ID *ids, uint32_t count)
{
	if (!uph_state.settings.general.flash_hints || count == 0)
		return;

	if (count > UPH_UI_FLASH_MAX_IDS)
		count = UPH_UI_FLASH_MAX_IDS;

	for (uint32_t i = 0; i < count; i++)
		uph__ui_flash_state.ids[i] = ids[i];

	uph__ui_flash_state.count = count;
	uph__ui_flash_state.start = naui_time();
	uph__ui_flash_state.active = true;
}

void uph_ui_flash(Leaf_ID id)
{
	uph_ui_flash_many(&id, 1);
}

static bool uph__ui_flash_targets(Leaf_ID id)
{
	for (uint32_t i = 0; i < uph__ui_flash_state.count; i++)
	{
		if (uph__ui_flash_state.ids[i].value == id.value)
			return true;
	}

	return false;
}

void uph_ui_flash_overlay(Leaf_ID id, Leaf_Rounding rounding)
{
	if (!uph__ui_flash_state.active || !uph__ui_flash_targets(id))
		return;

	const float t = (naui_time() - uph__ui_flash_state.start) / UPH_UI_FLASH_DURATION;
	if (t >= 1.0f || t < 0.0f)
	{
		uph__ui_flash_state.active = false;
		return;
	}

	const float pulse = 0.5f - 0.5f * cosf(t * UPH_UI_FLASH_PULSES * 2.0f * NAUI_PI);
	const float intensity = pulse * (1.0f - t * t);
	const Leaf_Color color = uph_state.colors.ui_selection;
	const Leaf_BoundingBox box = leaf_get_bounding_box(id);
	if (box.width <= 0.0f || box.height <= 0.0f)
		return;

	leaf({
		.size = { .width = LEAF_SIZE_FIXED(box.width), .height = LEAF_SIZE_FIXED(box.height) },
		.color = leaf_rgba(color.r, color.g, color.b, (uint8_t)(color.a * 0.35f * intensity)),
		.border = {
			.width = NAUI_DPI(2),
			.sides = LEAF_SIDE_ALL,
			.color = leaf_rgba(color.r, color.g, color.b, (uint8_t)(color.a * intensity))
		},
		.rounding = rounding,
		.positioning = LEAF_POSITIONING_FLOATING_TO_PARENT
	});
}

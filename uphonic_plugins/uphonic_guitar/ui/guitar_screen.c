static void upg_ui_banner(const Upl_Theme* theme)
{
 leaf({
        .size = { LEAF_SIZE_GROW, LEAF_SIZE_FIXED(20) },
        .padding = LEAF_PADDING_AXES(16, 12),
        .direction = LEAF_DIRECTION_HORIZONTAL,
        .child_alignment = { LEAF_ALIGN_X_LEFT, LEAF_ALIGN_Y_CENTER },
		.color = LEAF_COLOR_WHITE
    })
	{
        leaf_text("Uphonic Guitar",
        {
            .color = theme->text,
            .font_size = LEAF_SIZE_FIXED(32),
			.alignment = { LEAF_ALIGN_X_CENTER, LEAF_ALIGN_Y_CENTER }
        });

		leaf({
			.size = { LEAF_SIZE_PERCENT(10), LEAF_SIZE_GROW },
			.color = leaf_rgb(255, 0, 0)
		})
		{

		}

	}
}

static void upg_ui_parameters(const Upl_Theme* theme)
{

}

static void upg_ui_guitar(const Upl_Theme* theme)
{

}

static void upg_ui_piano(const Upl_Theme* theme)
{

}

static void upg__ui_entry(const Upl_Theme* theme)
{
	upg_ui_banner(theme);
	upg_ui_parameters(theme);
	upg_ui_guitar(theme);
	upg_ui_piano(theme);
}
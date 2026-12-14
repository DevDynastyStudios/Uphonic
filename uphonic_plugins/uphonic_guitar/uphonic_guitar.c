#include <stdint.h>

#include "upl.h"

#include "types.h"
#include "ui/guitar_screen.c"
#include "listener.c"
#include "excitation.c"
#include "resonator.c"
#include "simulation.c"

static const char* const k_features[] = { "instrument", "stereo", NULL };

static void upg__process(Upl_Plugin* upl, const Upl_AudioBlock* block)
{
	
}

static void upg__ui(Upl_Plugin* plugin)
{
	(void)plugin;
	const Upl_Theme* theme = upl_theme();

	leaf({
		.size = { LEAF_SIZE_FULL, LEAF_SIZE_FULL },
		.color = theme->background
	})
	{
		upg__ui_entry(theme);
	}
}

#define UPG_WINDOW_WIDTH 1080
const Upl_Descriptor upl_descriptor = {
	.id = "com.uphonic.guitars",
	.name = "Guitar Rewrite",
	.vendor = "Uphonic",
	.version = "1.0.0",
	.description = "Official Uphonic Guitar Plugin",
	.features = k_features,
	.params = NULL,
	.param_count = 0,
	.input_channels = 2,
	.output_channels = 2,
	.gui_width = UPG_WINDOW_WIDTH,
	.gui_height = UPG_WINDOW_WIDTH / 19 * 12,
	.process = upg__process,
	.ui = upg__ui
};

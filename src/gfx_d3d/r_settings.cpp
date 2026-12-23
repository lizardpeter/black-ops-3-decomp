// Applying the graphics settings that were changed. Source path and names not known; this file's name is descriptive.

#include "gfx_d3d/r_settings.h"

#include "gfx_d3d/r_settings_bodies.h"

struct Direct3DSettings
{
	static void Flush()
	{
		ComCall<void>(dx_context, CTX_Flush);
	}
};

// 141DCC390  file unknown
// Once a frame, on the main thread: gives the settings that wait for it their new values. A new texture filter needs new samplers,
// some settings need the images loaded again, more need every render target made again (then true). After that, when materials
// were loaded, sorts them.
bool sub_141DCC390()
{
	return settings::Apply<Direct3DSettings>();
}

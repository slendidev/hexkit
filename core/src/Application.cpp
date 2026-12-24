#include <cstdlib>
#include <cstring>

import CommonLib;

#include <Application.h>
#include <Config.h>

void Application::run() noexcept
{
	if (!m_backend->init()) {
		exit(1);
	}

	ConfigStore store;

	store.register_color("core/interface/primary_accent",
	    "Primary accent color", RGB::from_u32(0x662f2fff));
	store.register_color("core/interface/foreground", "Foreground color",
	    RGB::from_u32(0xffffffff));
	store.register_byte(
	    "core/audio/master_volume", "Master volume", 100, 0, 100);
	store.register_color("core/interface/background", "Background color",
	    RGB::from_u32(0x222222ff));
	store.register_color("core/interface/secondary_accent",
	    "Secondary accent color", RGB::from_u32(0x442222ff));

	store.dump();

	u8 *fb = new u8[SCREEN_W * SCREEN_H * 4];
	memset(fb, 0xff, SCREEN_W * SCREEN_H * 4);

	while (m_running) {
		m_backend->poll_events();
		if (m_backend->should_close()) {
			m_running = false;
		}

		m_backend->present(fb);
	}

	m_backend->uninit();
	delete[] fb;
}

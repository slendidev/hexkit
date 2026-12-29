module;

#include <cstdlib>
#include <cstring>

module HexKit;

import CommonLib;

namespace HexKit {

void Application::run() noexcept
{
	if (!m_backend->init()) {
		exit(1);
	}

	ConfigStore store;

	store.register_color("core/interface/primary_accent",
	    "Primary accent color", CL::Color(0x662f2fffu));
	store.register_color("core/interface/foreground", "Foreground color",
	    CL::Color(0xffffffffu));
	store.register_byte(
	    "core/audio/master_volume", "Master volume", 100, 0, 100);
	store.register_color("core/interface/background", "Background color",
	    CL::Color(0x222222ffu));
	store.register_color("core/interface/secondary_accent",
	    "Secondary accent color", CL::Color(0x442222ffu));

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

} // namespace HexKit

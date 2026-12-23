#include <Application.h>

#include <cstdlib>

void Application::run() noexcept
{
	if (!m_backend->init()) {
		exit(1);
	}

	uint8_t *fb = new uint8_t[SCREEN_W * SCREEN_H * 4];
	memset(fb, 0xff, SCREEN_W * SCREEN_H * 4);

	while (m_running) {
		m_backend->poll_events();
		if (m_backend->should_close()) {
			m_running = false;
		}

		m_backend->present(fb);
	}

	m_backend->uninit();
}

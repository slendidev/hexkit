#include <Application.h>

#include <cstdlib>
#include <cstring>

void Application::run() noexcept
{
	if (!m_backend->init()) {
		exit(1);
	}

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

module;

#include <cstdlib>
#include <cstring>

export module HexKit:Application;

import CommonLib;

import :Backend;
import :Config;
import :Renderer;

export namespace HexKit {

/// Main application state.
struct Application {
	Application(CL::Box<Backend> backend)
	    : m_backend { CL::move(backend) }
	{
	}

	Application(Application const &) = delete;
	Application(Application &&) = delete;

	Application &operator=(Application const &) = delete;
	Application &operator=(Application &&) = delete;

	void run() noexcept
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

		while (m_running) {
			m_backend->poll_events();
			if (m_backend->should_close()) {
				m_running = false;
			}

			m_renderer.clear(CL::Color<>::red());

			m_renderer.draw_rectangle(
			    CL::Color<>::blue(), { 20, 100 }, { 20, 50 });

			auto const &fb { m_renderer.swap().data() };
			m_backend->present(reinterpret_cast<u8 *>(fb));
		}

		m_backend->uninit();
	}

private:
	bool m_running { true };
	CL::Box<Backend> m_backend;

	Renderer m_renderer;
};

} // namespace HexKit

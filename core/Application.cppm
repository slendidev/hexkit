module;

export module HexKit:Application;

import CommonLib;

import :AppData;
import :Backend;
import :Config;
import :Font;
import :InputManager;
import :Renderer;
import :Screen;
import :ScreenManager;
import :TrackerScreens;

export namespace HexKit {

char const FONT_DATA[] {
#embed "font.hex"
};

/// Main application state.
struct Application {
	Application(CL::Box<Backend> backend)
	    : m_backend { CL::move(backend) }
	{
		m_config.register_color(InterfaceConfig::background, "Background color",
		    CL::Color(0x000000ffu));
		m_config.register_color(InterfaceConfig::foreground, "Foreground color",
		    CL::Color(0xffffffffu));
		m_config.register_color(InterfaceConfig::muted_foreground,
		    "Muted foreground color", CL::Color(0xaaaaaaffu));
		m_config.register_color(InterfaceConfig::primary_accent,
		    "Primary accent color", CL::Color(0xff6666ffu));
		m_config.register_color(InterfaceConfig::secondary_accent,
		    "Secondary accent color", CL::Color(0x7e9ab8ffu));
		m_config.register_color(InterfaceConfig::play_indicator,
		    "Play indicator color", CL::Color(0x10b600ffu));
		m_config.register_byte(
		    "core/audio/master_volume", "Master volume", 100, 0, 100);

		auto &song { m_screens.add_screen<SongScreen>() };
		auto &chain { m_screens.add_screen<ChainScreen>() };
		auto &phrase { m_screens.add_screen<PhraseScreen>() };
		auto &instrument { m_screens.add_screen<InstrumentScreen>() };
		auto &table { m_screens.add_screen<TableScreen>() };
		auto &settings { m_screens.add_screen<SettingsScreen>() };
		auto &project { m_screens.add_screen<ProjectScreen>() };
		auto &scale { m_screens.add_screen<ScaleScreen>() };
		auto &mods { m_screens.add_screen<InstrumentModsScreen>() };
		auto &pool { m_screens.add_screen<InstrumentPoolScreen>() };
		auto &mixer { m_screens.add_screen<MixerScreen>() };

		m_screens.add_transition(
		    song, Direction::Right, chain, &SongScreen::selected_chain);
		m_screens.add_transition(
		    chain, Direction::Right, phrase, &ChainScreen::selected_phrase);
		m_screens.add_transition(phrase, Direction::Right, instrument,
		    &PhraseScreen::selected_instrument);
		m_screens.add_return_transition(chain, Direction::Left, song);
		m_screens.add_return_transition(phrase, Direction::Left, chain);
		m_screens.add_return_transition(instrument, Direction::Left, phrase);
		m_screens.add_transition(instrument, Direction::Right, table,
		    &InstrumentScreen::selected_table_page);
		m_screens.add_return_transition(table, Direction::Left, instrument);

		m_screens.add_transition(song, Direction::Up, project);
		m_screens.add_transition(chain, Direction::Up, project);
		m_screens.add_transition(phrase, Direction::Up, project);
		m_screens.add_return_transition(project, Direction::Down, song);
		m_screens.add_return_transition(project, Direction::Down, chain);
		m_screens.add_return_transition(project, Direction::Down, phrase);
		m_screens.add_transition(project, Direction::Up, settings);
		m_screens.add_return_transition(settings, Direction::Down, project);
		m_screens.add_transition(instrument, Direction::Up, mods,
		    &InstrumentScreen::selected_instrument);
		m_screens.add_transition(
		    table, Direction::Up, mods, &TableScreen::selected_instrument);
		m_screens.add_transition(mods, Direction::Up, pool);
		m_screens.add_return_transition(mods, Direction::Down, instrument);
		m_screens.add_return_transition(mods, Direction::Down, table);
		m_screens.add_return_transition(pool, Direction::Down, mods);

		Screen *tracker_pages[] { &song, &chain, &phrase, &instrument, &table };
		for (auto *page : tracker_pages) {
			m_screens.add_transition(*page, Direction::Down, mixer);
			m_screens.add_return_transition(mixer, Direction::Up, *page);
		}

		// Give the initial project a few links to explore.
		m_data.song[0][0] = ChainId { 0x00 };
		m_data.song[0][1] = ChainId { 0x07 };
		m_data.chains[0x00][0].phrase = PhraseId { 0x00 };
		m_data.chains[0x07][0].phrase = PhraseId { 0x0b };
		m_data.chains[0x07][1].phrase = PhraseId { 0x0c };
		u8 const demo_phrases[] { 0x00, 0x0b, 0x0c };
		for (auto id : demo_phrases) {
			auto &step { m_data.phrases[id][0] };
			step.note = 60;
			step.velocity = 0x66;
			step.instrument = InstrumentId { 0x02 };
			step.effects[0] = Effect { 0x00, 0x04 };

			auto &step2 { m_data.phrases[id][1] };
			step2.note = 62;
			step2.velocity = 0x70;
			step2.instrument = InstrumentId { 0x01 };
		}
		m_data.instruments[0x02].table = TableId { 0x00 };
	}

	Application(Application const &) = delete;
	Application(Application &&) = delete;

	Application &operator=(Application const &) = delete;
	Application &operator=(Application &&) = delete;

	auto config() noexcept -> ConfigStore & { return m_config; }

	void run() noexcept
	{
		if (!m_backend->init())
			CL::panic("Failed to initialize the backend");

		Font font(CL::StringView(FONT_DATA, sizeof(FONT_DATA)));

		while (true) {
			m_backend->poll_events();
			if (m_backend->should_close())
				break;

			m_input.update(m_backend->input());
			m_renderer.clear(
			    m_config.get_color(InterfaceConfig::background).unwrap());

			ScreenContext ctx { m_data, m_input, m_renderer, font, m_config };
			m_screens.tick(ctx);
			m_screens.draw_title(m_renderer, font, { 16, 16 },
			    m_config.get_color(InterfaceConfig::foreground).unwrap());
			m_screens.draw_minimap(m_renderer, font, { 312, 32 },
			    m_config.get_color(InterfaceConfig::muted_foreground).unwrap(),
			    m_config.get_color(InterfaceConfig::primary_accent).unwrap());

			m_screens.draw_keyboard(m_renderer, m_data, { 314, 48 },
			    m_config.get_color(InterfaceConfig::foreground).unwrap(),
			    m_config.get_color(InterfaceConfig::muted_foreground).unwrap(),
			    m_config.get_color(InterfaceConfig::background).unwrap(),
			    m_config.get_color(InterfaceConfig::primary_accent).unwrap());

			m_renderer.draw_string(
			    m_config.get_color(InterfaceConfig::foreground).unwrap(), font,
			    CL::format(
			        "T:{}", m_data.project_config.get_byte("tempo").unwrap())
			        .view(),
			    { 312, 56 });

			auto const &fb { m_renderer.swap().data() };
			m_backend->present(reinterpret_cast<u8 *>(fb));
		}

		m_backend->uninit();
	}

private:
	ConfigStore m_config;
	AppData m_data;
	InputManager m_input;
	ScreenManager m_screens;
	CL::Box<Backend> m_backend;

	Renderer m_renderer;
};

} // namespace HexKit

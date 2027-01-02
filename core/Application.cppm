export module HexKit:Application;

import CommonLib;

import :AppData;
import :AudioEngine;
import :Backend;
import :Config;
import :Font;
import :FilePicker;
import :TextKeyboard;
import :PresetPicker;
import :Project;
import :InputManager;
import :Renderer;
import :Screen;
import :ScreenManager;
import :TrackerScreens;

export namespace HexKit {

#if defined(__clang__)
#	pragma clang diagnostic push
#	pragma clang diagnostic ignored "-Wc23-extensions"
#endif

char const FONT_DATA[] {
#embed "font.hex"
};

char const DEMO_DATA[] {
#embed "Demo.prj"
};

namespace InteractionSamples {
char const tap[] {
#embed "audio/sfx/tap-normal.pcm"
};
char const type[] {
#embed "audio/sfx/type-normal.pcm"
};
char const backspace[] {
#embed "audio/sfx/type-strong.pcm"
};
char const navigate[] {
#embed "audio/sfx/select-normal.pcm"
};
char const page[] {
#embed "audio/sfx/page-swoosh.pcm"
};
char const value[] {
#embed "audio/sfx/select-normal.pcm"
};
char const cancel[] {
#embed "audio/sfx/close-subtle.pcm"
};
#if defined(__clang__)
#	pragma clang diagnostic pop
#endif

template<usize N> auto sample(char const (&data)[N]) -> CL::Span<char const>
{
	return CL::Span<char const>(data, N);
}
}

struct Application {
	Application(CL::Box<Backend> backend)
	    : m_audio { m_data.instrument_types }
	    , m_backend { CL::move(backend) }
	{
		register_config();
		register_screens();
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

		m_data.user_data_directory = m_backend->user_data_directory();
		m_config.load(m_data.user_data_directory);

		if (!m_config.get_bool("core/start_empty_project").unwrap()
		    && !ProjectIO::load(m_data.project, m_data.instrument_types,
		        CL::Span<char const>(DEMO_DATA, sizeof(DEMO_DATA)), { }))
			CL::panic("Failed to load the embedded demo project");
		m_data.file_manager_directory = m_backend->file_manager_directory();
		Font font(CL::StringView(FONT_DATA, sizeof(FONT_DATA)));
		auto const started_ns = CL::time::monotonic_now().unwrap().nanoseconds;
		m_data.project.randomize_name(started_ns
		    ^ static_cast<u64>(CL::time::unix_seconds().unwrap_or(0)));
		CursorAnimation cursor_animation { };
		bool confirming_previous_frame { };
		GridClipboard clipboard { };

		while (true) {
			m_backend->poll_events();
			if (m_backend->should_close())
				break;

			auto const now_ns {
				CL::time::monotonic_now().unwrap().nanoseconds,
			};
			auto const elapsed_ns {
				now_ns >= started_ns ? now_ns - started_ns : 0,
			};
			m_input.update(m_backend->input(), elapsed_ns / 1000000);
			if (!m_text_keyboard.active())
				queue_interaction_sound();
			if (!m_confirm_overwrite && m_data.project_action != Action::New
			    && !m_picker.active() && !m_preset_picker.active()
			    && !m_text_keyboard.active()
			    && m_input.pressed(&InputState::play)) {
				auto request { m_screens.playback_request(m_data) };
				if (m_input.held(&InputState::mod))
					request.mode = PlaybackMode::Song;
				m_audio.toggle(m_data, request);
			}

			auto const elapsed {
				static_cast<float>(elapsed_ns) / 1000000000.f,
			};
			ScreenContext ctx {
				m_data,
				m_input,
				m_renderer,
				font,
				m_config,
				elapsed,
				cursor_animation,
				clipboard,
			};
			auto const previous_cursor_target { cursor_animation.target };
			auto const cursor_was_positioned { cursor_animation.positioned };
			m_renderer.clear(ctx.palette.background);
			cursor_animation.drawn_this_frame = false;
			m_data.status_hint = "";
			auto const confirming {
				m_confirm_overwrite || m_data.project_action == Action::New,
			};
			if (confirming && !confirming_previous_frame)
				cursor_animation.positioned = false;
			confirming_previous_frame = confirming;
			if (confirming)
				confirm_project_action(ctx, now_ns);
			else if (m_picker.active())
				tick_picker(ctx);
			else if (m_text_keyboard.active()) {
				m_text_keyboard.tick(ctx);
				queue_interaction_sound(true);
				if (!m_text_keyboard.active()) {
					m_data.text_keyboard_completed = true;
					m_data.text_keyboard_accepted = m_text_keyboard.accepted();
					if (m_text_keyboard.accepted())
						m_data.text_keyboard_value
						    = CL::String(m_text_keyboard.value());
				}
			} else if (m_preset_picker.active()) {
				bool const was_previewing { m_preset_picker.preview_held() };
				m_preset_picker.tick(ctx, m_audio);
				if (was_previewing
				    && (m_preset_picker.preview_changed()
				        || !m_preset_picker.active()
				        || m_input.held(&InputState::alt)))
					m_backend->discard_queued_audio();
				if (!m_preset_picker.active())
					m_audio.stop_preset_preview();
			} else
				tick_tracker(ctx);

			if (!m_input.page_changed() && !value_adjustment_held()
			    && !m_input.pressed(&InputState::alt)
			    && (m_input.navigation_moved()
			        || (cursor_was_positioned
			            && cursor_animation.drawn_this_frame
			            && (cursor_animation.target.x()
			                    != previous_cursor_target.x()
			                || cursor_animation.target.y()
			                    != previous_cursor_target.y()))))
				queue_navigation_sound();

			if (m_input.page_changed())
				queue_page_sound();

			if (m_config.changed)
				m_config.save(m_data.user_data_directory);

			cursor_animation.positioned = cursor_animation.drawn_this_frame;
			fill_audio();
			m_renderer.draw_string(ctx.palette.muted, font,
			    m_data.status_hint.view(), { 16, 252 });

			auto const &fb { m_renderer.swap(elapsed_ns).data() };
			m_backend->present(reinterpret_cast<u8 *>(fb));
		}

		m_backend->uninit();
	}

private:
	void register_config()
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
		m_config.register_bool(
		    InterfaceConfig::cursor_animations, "Cursor animations", true);
		m_config.register_bool(
		    InterfaceConfig::page_animations, "Page animations", true);
		m_config.register_bool("core/note_preview", "Note preview", true);
		m_config.register_bool(
		    "core/start_empty_project", "Start with empty project", false);
		m_config.register_byte(InterfaceConfig::interaction_volume,
		    "Interaction sounds", 75, 0, 100);
		m_config.register_byte(
		    "core/master_volume", "Master volume", 100, 0, 100);
	}

	void register_screens()
	{
		auto &song { m_screens.add_screen<SongScreen>() };
		auto &chain { m_screens.add_screen<ChainScreen>() };
		auto &phrase { m_screens.add_screen<PhraseScreen>() };
		auto &instrument { m_screens.add_screen<InstrumentScreen>() };
		auto &table { m_screens.add_screen<TableScreen>() };
		auto &settings { m_screens.add_screen<SettingsScreen>() };
		auto &project { m_screens.add_screen<ProjectScreen>() };
		auto &groove { m_screens.add_screen<GrooveScreen>() };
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
		    &InstrumentScreen::selected_instrument);
		m_screens.add_return_transition(table, Direction::Left, instrument);

		m_screens.add_transition(song, Direction::Up, project);
		m_screens.add_transition(chain, Direction::Up, project);
		m_screens.add_transition(phrase, Direction::Up, groove);
		m_screens.add_return_transition(project, Direction::Down, song);
		m_screens.add_return_transition(project, Direction::Down, chain);
		m_screens.add_return_transition(groove, Direction::Down, phrase);
		m_screens.add_transition(project, Direction::Up, settings);
		m_screens.add_return_transition(settings, Direction::Down, project);
		m_screens.add_transition(instrument, Direction::Up, mods,
		    &InstrumentScreen::selected_instrument);
		m_screens.add_transition(
		    table, Direction::Up, mods, &TableScreen::selected_instrument);
		m_screens.add_transition(mods, Direction::Up, pool,
		    &InstrumentModsScreen::selected_instrument);
		m_screens.add_return_transition(mods, Direction::Down, instrument);
		m_screens.add_return_transition(mods, Direction::Down, table);
		m_screens.add_return_transition(pool, Direction::Down, mods);

		Screen *tracker_pages[] { &song, &chain, &phrase, &instrument, &table };

		for (auto *page : tracker_pages) {
			m_screens.add_transition(*page, Direction::Down, mixer);
			m_screens.add_return_transition(mixer, Direction::Up, *page);
		}
	}

	using Action = AppData::ProjectAction;

	struct InteractionVoice {
		CL::Span<char const> sample;
		float position { };
	};

	void queue_sound(CL::Span<char const> sample)
	{
		if (m_audio.note_preview_active())
			return;
		for (auto &voice : m_sfx.iter()) {
			if (static_cast<usize>(voice.position) >= voice.sample.size() / 2) {
				voice = { sample, 0.f };
				return;
			}
		}

		m_sfx[m_next_sfx] = { sample, 0.f };
		m_next_sfx = (m_next_sfx + 1) % m_sfx.size();
	}

	auto value_adjustment_held() const -> bool
	{
		return m_input.held(&InputState::enter)
		    || (m_input.held(&InputState::alt)
		        && !m_input.held(&InputState::mod));
	}

	void queue_interaction_sound(bool text_keyboard = false)
	{
		if (m_audio.playing() || m_input.held(&InputState::play)
		    || m_picker.preview_held() || m_preset_picker.preview_held()) {
			for (auto &voice : m_sfx.iter())
				voice = { };
			return;
		}

		CL::Span<char const> sample;
		if (text_keyboard && m_input.pressed(&InputState::alt)) {
			sample = InteractionSamples::sample(InteractionSamples::cancel);
		} else if (m_input.pressed(&InputState::enter)) {
			auto const sound {
				text_keyboard ? m_text_keyboard.press_sound()
				              : TextKeyboard::PressSound::Tap,
			};

			switch (sound) {
			case TextKeyboard::PressSound::None:
				return;
			case TextKeyboard::PressSound::Tap:
				sample = InteractionSamples::sample(InteractionSamples::tap);
				break;
			case TextKeyboard::PressSound::Type:
				sample = InteractionSamples::sample(InteractionSamples::type);
				break;
			case TextKeyboard::PressSound::Backspace:
				sample
				    = InteractionSamples::sample(InteractionSamples::backspace);
				break;
			}
		} else if (value_adjustment_held()
		    && (m_input.repeated(&InputState::up)
		        || m_input.repeated(&InputState::down)
		        || m_input.repeated(&InputState::left)
		        || m_input.repeated(&InputState::right))) {
			sample = InteractionSamples::sample(InteractionSamples::value);
		} else if (m_input.pressed(&InputState::alt)) {
			sample = InteractionSamples::sample(InteractionSamples::cancel);
		} else {
			return;
		}

		queue_sound(sample);
	}

	void queue_navigation_sound()
	{
		if (m_audio.playing() || m_input.held(&InputState::play)
		    || m_picker.preview_held() || m_preset_picker.preview_held())
			return;

		if (!m_input.repeated(&InputState::up)
		    && !m_input.repeated(&InputState::down)
		    && !m_input.repeated(&InputState::left)
		    && !m_input.repeated(&InputState::right))
			return;

		queue_sound(InteractionSamples::sample(InteractionSamples::navigate));
	}

	void queue_page_sound()
	{
		if (m_audio.playing() || m_input.held(&InputState::play)
		    || m_picker.preview_held() || m_preset_picker.preview_held())
			return;

		queue_sound(InteractionSamples::sample(InteractionSamples::page));
	}

	void mix_interaction_sound(AudioBufferView buffer, float gain)
	{
		if (!buffer.sample_rate || !buffer.channels)
			return;

		auto const step { 48000.f / static_cast<float>(buffer.sample_rate) };
		for (auto &voice : m_sfx.iter()) {
			for (usize frame { };
			    frame < buffer.samples.size() / buffer.channels
			    && static_cast<usize>(voice.position) < voice.sample.size() / 2;
			    ++frame) {
				auto const offset { static_cast<usize>(voice.position) * 2 };
				auto const bits {
					static_cast<u16>(static_cast<u8>(voice.sample[offset]))
					    | static_cast<u16>(
					          static_cast<u8>(voice.sample[offset + 1]))
					        << 8,
				};
				auto const value { bits < 32768 ? int(bits)
					                            : int(bits) - 65536 };
				auto const sample { static_cast<float>(value) / 32768.f
					* gain };
				for (u32 channel { }; channel < buffer.channels; ++channel) {
					auto &output {
						buffer.samples[frame * buffer.channels + channel]
					};
					output = CL::Math::clamp(output + sample, -1.f, 1.f);
				}
				voice.position += step;
			}
		}
	}

	static auto is_render(Action action) -> bool
	{
		switch (action) {
		case Action::Render:
		case Action::RenderStems:
			return true;
		default:
			return false;
		}
	}

	static auto selects_directory(Action action) -> bool
	{
		return action == Action::Save || is_render(action);
	}

	void confirm_project_action(ScreenContext &ctx, u64 now_ns)
	{
		bool const is_new { m_data.project_action == Action::New };
		bool const is_export { is_render(m_confirm_action) && !is_new };
		auto const question { m_data.confirmation_question.view() };

		m_renderer.draw_string(ctx.palette.foreground, ctx.font, question,
		    { (SCREEN_W - m_renderer.measure_string(question).x()) / 2.f, 42 });

		if (m_input.repeated(&InputState::left)
		    || m_input.repeated(&InputState::right))
			m_confirm_yes = !m_confirm_yes;

		CL::StringView const labels[] { "No", "Yes" };
		for (int i { }; i < 2; ++i) {
			auto const size { m_renderer.measure_string(labels[i]) };
			smath::Vec2 const pos {
				float(SCREEN_W / 2.f) + (i ? 24.f : -48.f),
				(SCREEN_H - size.y()) / 2.f,
			};

			m_renderer.draw_string(
			    ctx.palette.foreground, ctx.font, labels[i], pos);

			if (bool(i) == m_confirm_yes)
				ctx.draw_cursor(pos, size);
		}

		bool const cancelled { m_input.pressed(&InputState::alt)
			|| (m_input.pressed(&InputState::enter) && !m_confirm_yes) };
		bool const accepted { m_input.pressed(&InputState::enter)
			&& m_confirm_yes };
		if (!cancelled && !accepted)
			return;

		m_confirm_yes = false;
		if (is_new) {
			if (accepted)
				new_project(now_ns);
			m_data.project_action = Action::None;
			m_data.project_message
			    = accepted ? "New project created" : "New project cancelled";
		} else if (cancelled) {
			m_confirm_overwrite = false;
			m_data.project_message
			    = is_export ? "Render cancelled" : "Save cancelled";
		} else if (is_export) {
			render_project(m_confirm_action, m_confirm_path, ctx, true);
		} else {
			save_project(true);
		}
	}

	void tick_picker(ScreenContext &ctx)
	{
		bool const was_previewing { m_picker.preview_held() };
		m_picker.tick(ctx);
		auto const preview { m_picker.take_preview_request() };
		if (was_previewing
		    && (!m_picker.preview_held() || !preview.is_empty())) {
			if (m_picker.active() && !m_input.held(&InputState::play))
				m_audio.release_preview();
			else {
				m_audio.stop_preview();
				m_backend->discard_queued_audio();
			}
		}
		if (!preview.is_empty() && !m_audio.preview(preview.view()))
			m_renderer.draw_string(
			    ctx.palette.muted, ctx.font, "Could not load WAV", { 16, 4 });

		if (m_picker.active())
			return;

		if (CL::fs::read_dir(m_picker.directory()).is_ok())
			m_data.file_manager_directory = CL::Path(m_picker.directory());

		m_audio.stop_preview();
		auto const action { m_data.project_action };
		m_data.project_action = Action::None;
		if (action == Action::None) {
			m_data.file_picker_completed = true;
			m_data.file_picker_accepted = m_picker.accepted();
			if (m_picker.accepted())
				m_data.file_picker_path = CL::Path(m_picker.selected_path());
			return;
		}

		if (!m_picker.accepted())
			return;

		CL::Path path { m_picker.selected_path() };
		if (selects_directory(action) && CL::fs::read_dir(path.view()).is_ok())
			m_data.file_manager_directory = CL::Path(path.view());
		if (action == Action::Save) {
			m_save_directory = CL::move(path);
			save_project(false);
			return;
		}
		if (is_render(action)) {
			auto target { AudioEngine::export_target(
				m_data, path, action == Action::RenderStems) };
			auto const exists { CL::fs::exists(target.view()) };
			if (exists.is_err()) {
				m_data.project_message = "Render failed (cannot check output)";
				return;
			}
			if (*exists) {
				m_confirm_overwrite = true;
				m_data.confirmation_question = "Overwrite existing output?";
				m_confirm_action = action;
				m_confirm_path = CL::move(path);
				return;
			}
			render_project(action, path, ctx, false);
			return;
		}

		if (action == Action::Load) {
			if (m_audio.playing())
				m_audio.toggle(m_data, PlaybackRequest { });
			m_data.project_message
			    = ProjectIO::load(m_data.project, m_data.instrument_types, path)
			    ? "Project loaded"
			    : "Load failed (file or sample invalid)";
		}
	}

	void render_project(
	    Action action, CL::Path const &path, ScreenContext &ctx, bool overwrite)
	{
		m_confirm_overwrite = false;
		if (m_audio.playing())
			m_audio.toggle(m_data, PlaybackRequest { });
		m_renderer.clear(ctx.palette.background);
		CL::StringView const message { "Rendering..." };
		auto const size { m_renderer.measure_string(message) };
		m_renderer.draw_string(ctx.palette.foreground, ctx.font, message,
		    { (SCREEN_W - size.x()) / 2.f, (SCREEN_H - size.y()) / 2.f });
		m_backend->present(reinterpret_cast<u8 *>(m_renderer.swap(0).data()));
		bool const ok { ProjectIO::is_valid_name(
			                m_data.project.project_name.view())
			&& (action == Action::Render
			        ? AudioEngine::export_wav(m_data, path, -1, overwrite)
			        : AudioEngine::export_stems(m_data, path, overwrite)) };
		m_data.project_message = ok
		    ? (action == Action::Render ? "WAV rendered" : "WAV stems rendered")
		    : "Render failed (name, song or file)";
	}

	void save_project(bool overwrite)
	{
		m_confirm_action = Action::None;
		auto const result {
			ProjectIO::save(m_data.project, m_save_directory, overwrite),
		};
		m_confirm_overwrite = result == ProjectIO::SaveResult::Exists;
		if (m_confirm_overwrite)
			m_data.confirmation_question = "Overwrite existing project?";
		if (!m_confirm_overwrite)
			m_data.project_message = result == ProjectIO::SaveResult::Saved
			    ? "Project saved"
			    : "Save failed";
	}

	void tick_tracker(ScreenContext &ctx)
	{
		auto const &font { ctx.font };
		m_screens.tick(ctx);
		if (m_data.text_keyboard_requested) {
			m_data.text_keyboard_requested = false;
			ctx.cursor_animation.positioned = false;
			ctx.cursor_animation.drawn_this_frame = false;
			m_text_keyboard.open(m_data.text_keyboard_title.view(),
			    m_data.text_keyboard_initial.view(),
			    m_data.text_keyboard_filename);
			return;
		}
		if (m_data.preset_picker_requested) {
			m_data.preset_picker_requested = false;
			m_preset_picker.open(m_data, m_data.preset_picker_instrument);
			return;
		}
		if (m_data.note_preview) {
			m_audio.preview_note(*m_data.note_preview);
			for (auto &voice : m_sfx.iter())
				voice = { };
			m_data.note_preview = { };
		}

		if (!m_data.screen_chrome_hidden) {
			m_screens.draw_title(
			    m_renderer, font, { 16, 16 }, ctx.palette.foreground);
			m_screens.draw_minimap(m_renderer, font, { 312, 32 },
			    ctx.palette.muted, ctx.palette.accent);
			if (!m_data.sidebar_hidden) {
				m_screens.draw_keyboard(m_renderer, font, m_data, { 314, 48 },
				    ctx.palette.foreground, ctx.palette.muted,
				    ctx.palette.background, ctx.palette.accent, m_meter_left,
				    m_meter_right);
				m_renderer.draw_string(ctx.palette.foreground, font,
				    CL::format("T:{}",
				        m_data.project.project_config.get_byte("tempo")
				            .unwrap())
				        .view(),
				    { 312, 56 });
			}
		}
		if (m_data.file_picker_requested) {
			m_data.file_picker_requested = false;
			if (CL::fs::read_dir(m_data.file_picker_initial_directory.view())
			        .is_err())
				m_data.file_picker_initial_directory
				    = m_backend->file_manager_directory();
			m_picker.open(m_data.file_picker_title.view(),
			    m_data.file_picker_extension.view(),
			    m_data.file_picker_initial_directory.view(),
			    selects_directory(m_data.project_action));
		}
	}

	void fill_audio()
	{
		m_audio.prepare(m_data.instrument_types);

		// Refill a bounded number of buffers per frame so low display frame
		// rates do not starve an audio device running at 48 kHz.
		float const decay { CL::Math::max(0.f, 1.f - m_renderer.dt() * 5.f) };
		m_meter_left *= decay;
		m_meter_right *= decay;

		for (auto &channel : m_data.channel_peaks)
			for (auto &peak : channel)
				peak *= decay;
		float const output_gain {
			m_config.get_byte("core/master_volume").unwrap() / 100.f,
		};

		float const interaction_gain {
			output_gain
			    * m_config.get_byte(InterfaceConfig::interaction_volume)
			        .unwrap()
			    * 0.03f,
		};

		for (int i { 0 }; i < 4; ++i) {
			auto audio { m_backend->acquire_audio_buffer() };
			if (audio.samples.empty() || audio.channels == 0)
				break;

			if (!m_audio.prepare_audio(m_data, audio)) {
				for (auto &sample : audio.samples.iter())
					sample = 0.f;
				// UI sounds do not depend on instrument preparation. Do not
				// leave their playback positions stalled on a failed prepare.
				if (!m_audio.note_preview_active())
					mix_interaction_sound(audio, interaction_gain);
				m_backend->submit_audio(audio.samples.size() / audio.channels);
				continue;
			}
			m_audio.render(m_data, audio, output_gain);
			if (audio.channels == 2) {
				for (usize frame { }; frame < audio.samples.size() / 2;
				    ++frame) {
					m_meter_left = CL::Math::max(
					    m_meter_left, CL::Math::abs(audio.samples[frame * 2]));
					m_meter_right = CL::Math::max(m_meter_right,
					    CL::Math::abs(audio.samples[frame * 2 + 1]));
				}
			}
			mix_interaction_sound(audio, interaction_gain);

			m_backend->submit_audio(audio.samples.size() / audio.channels);
		}
	}

	void new_project(u64 seed)
	{
		CL::Box<ProjectData> fresh { m_data.instrument_types };
		fresh->randomize_name(seed);

		while (fresh->project_name.view() == m_data.project.project_name.view())
			fresh->randomize_name(++seed);
		for (usize i { }; i < fresh->instruments.size(); ++i)
			fresh->instruments[i].sample.generation
			    = m_data.project.instruments[i].sample.generation + 1;

		// Replace the engine too, so no voices or effect tails survive.
		CL::Box<AudioEngine> silent { m_data.instrument_types };
		m_audio = CL::move(*silent);
		m_data.project = CL::move(*fresh);
		m_data.playing = false;
		m_data.playheads = { };
		m_data.selected_song_row = 0;
		m_data.selected_song_track = 0;
		m_data.selected_chain_row = 0;
		m_data.selected_chain = { };
		m_data.focused_instrument = InstrumentId { 0 };
		m_meter_left = m_meter_right = 0.f;
	}

	float m_meter_left { }, m_meter_right { };
	CL::Array<InteractionVoice, 16> m_sfx { };
	usize m_next_sfx { };
	AppData m_data;
	AudioEngine m_audio;
	FilePicker m_picker;
	TextKeyboard m_text_keyboard;
	PresetPicker m_preset_picker;
	bool m_confirm_overwrite { };
	CL::Path m_save_directory;
	Action m_confirm_action { Action::None };
	CL::Path m_confirm_path;
	bool m_confirm_yes { };
	ConfigStore m_config;
	InputManager m_input;
	ScreenManager m_screens;
	CL::Box<Backend> m_backend;

	Renderer m_renderer;
};

} // namespace HexKit

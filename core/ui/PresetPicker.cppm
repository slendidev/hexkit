module;

#include <tsf.h>

export module HexKit:PresetPicker;

import CommonLib;
import :AppData;
import :AudioEngine;
import :Sample;
import :Grid;
import :Instruments;
import :Project;
import :Screen;

export namespace HexKit {

struct PresetPicker {
	struct Entry {
		CL::String name;
		CL::Path path;
		bool soundfont { };
		u8 program { };
	};

	auto active() const -> bool { return m_active; }

	void open(AppData &data, InstrumentId id)
	{
		m_active = true;
		m_id = id;
		m_selected = m_scroll = 0;
		m_alt_pending = false;
		m_preview_held = false;
		m_error.clear();
		m_entries.clear();
		m_directory = data.user_data_directory;
		if (m_directory.is_empty()) {
			m_error = "User data directory unavailable";
			return;
		}

		m_directory.push(CL::PathView("presets"));
		auto const type { data.project.instruments[id.value].type };
		m_directory.push(CL::PathView(data.instrument_types[type].name.view()));
		auto const exists { CL::fs::exists(m_directory.view()) };
		if (exists.is_err() || CL::fs::make_dirs(m_directory.view()).is_err()) {
			m_error = "Could not open preset directory";
			return;
		}
		if (has_factory_presets(data.instrument_types[type])) {
			CL::Path marker { m_directory };
			auto const &presets { data.instrument_types[type].presets };
			marker.push(CL::PathView(presets.marker));
			CL::Path v4 { m_directory };
			v4.push(CL::PathView(".factory-v4"));
			auto const modern_seeded { CL::fs::exists(v4.view()) };
			CL::Path v3 { m_directory };
			v3.push(CL::PathView(".factory-v3"));
			auto const expanded { CL::fs::exists(v3.view()) };
			CL::Path previous { m_directory };
			previous.push(CL::PathView(".factory-v2"));
			auto const old_seeded { CL::fs::exists(previous.view()) };
			auto const seeded { CL::fs::exists(marker.view()) };
			if (seeded.is_err() || old_seeded.is_err() || expanded.is_err()
			    || modern_seeded.is_err()) {
				m_error = "Could not inspect preset directory";
			} else if (!*seeded
			    && seed(data, type, *old_seeded,
			        presets.upgrade_expanded
			            && (*expanded || *modern_seeded))) {
				auto file { CL::fs::File::create(marker.view()) };
				if (file.is_err() || file->close().is_err())
					m_error = "Could not record factory preset state";
			}
		}
		refresh(data);
	}

	auto preview_held() const -> bool { return m_active && m_preview_held; }
	auto preview_changed() const -> bool { return m_preview_changed; }

	void tick(ScreenContext &ctx, AudioEngine &audio)
	{
		auto const &input { ctx.input };
		auto const previous_selection { m_selected };
		m_preview_changed = false;
		if (!input.held(&InputState::play) || input.held(&InputState::alt)) {
			if (m_preview_held) {
				if (input.held(&InputState::alt))
					audio.stop_preset_preview();
				else
					audio.release_preset_preview();
			}
			m_preview_held = false;
		}
		if (input.pressed(&InputState::alt))
			m_alt_pending = true;
		if (input.held(&InputState::alt) && input.held(&InputState::enter)
		    && (input.pressed(&InputState::enter)
		        || input.pressed(&InputState::alt))) {
			m_alt_pending = false;
			audio.stop_preset_preview();
			if (m_selected > 0 && m_selected <= m_entries.size()) {
				auto const &entry { m_entries[m_selected - 1] };
				if (entry.soundfont) {
					m_error = "SoundFont programs are read-only";
				} else {
					auto removed { CL::fs::remove(entry.path.view()) };
					if (removed.is_err() || !*removed)
						m_error = "Could not delete preset";
					else {
						m_error = "Preset deleted";
						refresh(ctx.data);
						m_selected
						    = CL::Math::min(m_selected, m_entries.size());
					}
				}
			}
		} else if (!input.held(&InputState::alt) && m_alt_pending) {
			m_active = false;
			m_alt_pending = false;
			return;
		} else if (!input.held(&InputState::alt)) {
			usize const count { m_entries.size() + 1 };
			if (input.repeated(&InputState::left) && m_selected % 3 > 0)
				--m_selected;
			if (input.repeated(&InputState::right) && m_selected % 3 < 2
			    && m_selected + 1 < count)
				++m_selected;
			if (input.repeated(&InputState::up) && m_selected >= 3)
				m_selected -= 3;
			if (input.repeated(&InputState::down) && m_selected + 3 < count)
				m_selected += 3;
			if (m_selected != previous_selection) {
				input.mark_navigation_moved();
				m_preview_changed = true;
				audio.stop_preset_preview();
				m_preview_held = false;
			}
			if (input.held(&InputState::play) && m_selected
			    && !m_preview_held) {
				m_preview_held = true;
				if (preview(ctx.data, audio, m_entries[m_selected - 1]))
					m_error.clear();
				else
					m_error = "Could not preview preset or sample";
			}
			if (input.pressed(&InputState::enter)) {
				if (!m_selected) {
					if (add_current(ctx.data)) {
						m_error = "Current instrument added";
						refresh(ctx.data);
					} else
						m_error = "Could not save preset";
				} else if (m_entries[m_selected - 1].soundfont) {
					ctx.data.project.instruments[m_id.value].parameters.set(
					    0, m_entries[m_selected - 1].program);
					m_active = false;
					ctx.data.status_hint = "SoundFont program selected";
					return;
				} else if (load(ctx.data, m_entries[m_selected - 1].path)) {
					m_active = false;
					ctx.data.status_hint = "Preset loaded";
					return;
				} else
					m_error = "Could not load preset or sample";
			}
		}

		constexpr usize visible_rows { 18 };
		usize const row { m_selected / 3 };
		if (row < m_scroll)
			m_scroll = row;
		if (row >= m_scroll + visible_rows)
			m_scroll = row - visible_rows + 1;
		auto const &instrument { ctx.data.project.instruments[m_id.value] };
		auto const title { CL::format(
			"{} presets", ctx.data.instrument_types[instrument.type].name) };
		draw_text(ctx, title.view(), { 16, 16 }, ctx.palette.foreground);
		if (!m_error.is_empty())
			draw_text(ctx, m_error.view(), { 16, 28 }, ctx.palette.muted);
		for (usize i { }; i < m_entries.size() + 1; ++i) {
			usize const item_row { i / 3 };
			if (item_row < m_scroll || item_row >= m_scroll + visible_rows)
				continue;
			CL::StringView name { i == 0 ? CL::StringView("+ Add current")
				                         : m_entries[i - 1].name.view() };
			if (name.size() > 13)
				name = name.substring(0, 13);
			GridCell { ctx,
				{ 16.f + float(i % 3) * 112.f,
				    44.f + float(item_row - m_scroll) * 12.f },
				i == m_selected }
			    .text(name);
		}
	}

private:
	friend auto matrix_preset_names() -> CL::Span<CL::StringView const>;
	friend auto wave_preset_names() -> CL::Span<CL::StringView const>;
	friend auto prism_preset_names() -> CL::Span<CL::StringView const>;
	friend void configure_matrix_preset(Instrument &, usize);
	friend void configure_wave_preset(Instrument &, usize);
	friend void configure_prism_preset(Instrument &, usize);

	// Sample-backed instruments require a user-selected source file.
	static auto has_factory_presets(InstrumentType const &type) -> bool
	{
		return type.presets.names && type.presets.configure;
	}

	struct PrismPreset {
		u8 engine, harmonics, timbre, morph, decay, colour, aux, level;
		u8 release, delay, reverb;
	};
	static constexpr PrismPreset prism_presets[] {
		{ 0, 100, 75, 180, 105, 190, 0, 145, 30, 0, 0 },
		{ 1, 95, 115, 155, 145, 190, 0, 120, 40, 25, 15 },
		{ 2, 45, 95, 85, 155, 190, 0, 110, 45, 15, 35 },
		{ 3, 90, 135, 105, 175, 210, 0, 100, 55, 30, 50 },
		{ 4, 60, 75, 110, 180, 150, 0, 110, 65, 0, 45 },
		{ 5, 105, 90, 135, 220, 150, 0, 90, 100, 20, 65 },
		{ 6, 100, 100, 125, 220, 165, 0, 100, 95, 0, 50 },
		{ 7, 80, 100, 155, 90, 220, 0, 100, 20, 20, 0 },
		{ 8, 20, 30, 30, 150, 125, 0, 145, 25, 0, 0 },
		{ 9, 70, 110, 70, 125, 170, 0, 130, 30, 0, 0 },
		{ 10, 65, 105, 45, 100, 185, 0, 115, 30, 25, 20 },
		{ 11, 110, 90, 140, 210, 145, 0, 85, 95, 20, 65 },
		{ 12, 75, 85, 100, 205, 170, 0, 110, 55, 0, 25 },
		{ 13, 95, 100, 135, 150, 190, 0, 110, 40, 25, 20 },
		{ 14, 80, 100, 110, 100, 180, 0, 85, 30, 20, 30 },
		{ 15, 95, 110, 145, 145, 200, 0, 100, 35, 0, 15 },
		{ 16, 100, 85, 100, 220, 145, 0, 80, 100, 0, 60 },
		{ 17, 80, 100, 90, 200, 130, 0, 75, 85, 0, 60 },
		{ 18, 100, 120, 100, 110, 190, 0, 90, 30, 15, 20 },
		{ 19, 85, 105, 110, 150, 180, 0, 115, 45, 15, 30 },
		{ 20, 90, 100, 150, 180, 200, 0, 100, 60, 0, 45 },
		{ 21, 45, 95, 45, 125, 180, 0, 180, 25, 0, 0 },
		{ 22, 110, 110, 95, 100, 190, 0, 130, 25, 0, 0 },
		{ 23, 100, 155, 65, 45, 200, 0, 85, 12, 0, 0 },
		{ 23, 110, 145, 125, 155, 210, 0, 80, 45, 0, 10 },
		{ 21, 100, 155, 90, 110, 210, 0, 160, 25, 0, 0 },
		{ 0, 45, 55, 130, 160, 160, 0, 135, 35, 0, 0 },
		{ 14, 115, 65, 80, 150, 135, 0, 85, 50, 65, 35 },
		{ 10, 15, 45, 20, 145, 130, 0, 140, 30, 0, 0 },
		{ 20, 150, 155, 190, 65, 220, 0, 100, 20, 0, 10 },
		{ 8, 110, 150, 90, 160, 185, 110, 110, 40, 20, 15 },
		{ 12, 120, 65, 155, 220, 145, 0, 85, 100, 0, 65 },
	};

	static auto matrix_names() -> CL::Span<CL::StringView const>
	{
		static constexpr CL::StringView matrix[] { "Electric Key", "FM Bass",
			"Steel Bell", "Warm Pad", "Reed Organ", "Marimba", "Brass",
			"Glass Pluck", "Metal Hit", "Sine Choir", "Deep FM Bass",
			"Rubber FM", "Acid FM", "Metal Bass", "Soft Bass", "Octave Bass",
			"FM Clav", "Velvet EP", "Bright EP", "Toy Keys", "FM Piano",
			"Celesta", "Church Organ", "Drawbar", "Jazz FM", "FM Flute",
			"Oboe FM", "FM Trumpet", "French Horn", "FM Strings", "Halo Pad",
			"Dark FM Pad", "Glass Pad", "Warm Drone", "FM Lead", "Scream Lead",
			"Soft Lead", "Alien Lead", "Wood Block", "FM Kalimba", "Gamelan",
			"Tubular Bell", "Tiny Bell", "Gong", "FM Rim", "FM Hat",
			"FM Cymbal", "FM Zap", "Space Bell", "Ghost Keys" };
		return CL::Span<CL::StringView const>(
		    matrix, sizeof(matrix) / sizeof(matrix[0]));
	}

	static auto wave_names() -> CL::Span<CL::StringView const>
	{
		static constexpr CL::StringView wave[] { "Round Bass", "Acid Bass",
			"Pulse Lead", "Soft Pad", "Glass Keys", "Chip Pluck", "Warm Organ",
			"Wah Clav", "Noise Hat", "Slow Sweep", "Soft Flute", "Retro Lead",
			"Sub Sine", "Rubber Bass", "Reese Bass", "Square Bass", "Dirty Sub",
			"Zap Bass", "Deep Pulse", "Growl Bass", "Saw Lead", "Thin Lead",
			"Sync Lead", "Tri Lead", "Bit Lead", "Nasal Lead", "Dream Lead",
			"Arcade Lead", "Cloud Pad", "Dark Pad", "Air Pad", "Pulse Pad",
			"Ice Pad", "Tape Pad", "Drone", "Space Choir", "Soft Piano",
			"Toy Piano", "Clavinet", "Pipe Organ", "Jazz Organ", "Hollow Flute",
			"Reed Pipe", "Synth Brass", "Wood Pluck", "Wire Pluck",
			"Harp Pluck", "Chip Arp", "Noise Snare", "Closed Hat", "Open Hat",
			"Noise Clap", "Wind FX", "Laser FX", "Radio FX", "Ocean FX" };
		return CL::Span<CL::StringView const>(
		    wave, sizeof(wave) / sizeof(wave[0]));
	}

	static auto prism_names() -> CL::Span<CL::StringView const>
	{
		static constexpr CL::StringView prism[] {
			"Acid Circuit",
			"Phase Lead",
			"FM Keys",
			"FM Glass",
			"FM Velvet",
			"Terrain Pad",
			"Tape Strings",
			"Chip Arp",
			"Round Sub",
			"Folded Bass",
			"FM Pluck",
			"Grain Cloud",
			"Soft Organ",
			"Table Lead",
			"Chord Stab",
			"Vowel Bot",
			"Swarm Pad",
			"Noise Wash",
			"Dust Hits",
			"Wire Pluck",
			"Modal Bell",
			"Deep Kick",
			"Dry Snare",
			"Closed Hat",
			"Open Hat",
			"Hard Kick",
			"Rubber Bass",
			"Dub Chord",
			"FM Sub",
			"Metal Rim",
			"Hollow Lead",
			"Air Choir",
		};
		static_assert(sizeof(prism) / sizeof(prism[0])
		    == sizeof(prism_presets) / sizeof(prism_presets[0]));
		return CL::Span<CL::StringView const>(
		    prism, sizeof(prism) / sizeof(prism[0]));
	}

	static void set_envelope(
	    InstrumentMod &mod, u8 attack, u8 decay, u8 sustain, u8 release)
	{
		mod = InstrumentMod { .type = static_cast<u8>(ModType::Adsr),
			.target = static_cast<u8>(ModTarget::Volume),
			.depth = 255,
			.attack = attack,
			.decay = decay,
			.sustain = sustain,
			.release = release };
	}

	static void configure_prism(Instrument &instrument, usize index)
	{
		auto const &v { prism_presets[index] };
		auto &p { instrument.parameters };
		using P = PrismSynthVoice;
		p.set(P::Engine, v.engine);
		p.set(P::Harmonics, v.harmonics);
		p.set(P::Timbre, v.timbre);
		p.set(P::Morph, v.morph);
		p.set(P::Decay, v.decay);
		p.set(P::Colour, v.colour);
		p.set(P::Aux, v.aux);
		p.set(P::Level, v.level);
		p.set(P::Release, v.release);
		p.set(P::Delay, v.delay);
		p.set(P::Reverb, v.reverb);
	}

	static void configure_wave(Instrument &instrument, usize index)
	{
		struct Voice {
			u8 shape, size, filter, cutoff, resonance, drive, multiply, warp;
			u8 attack, decay, sustain, release, chorus, delay, reverb;
			u8 filter_env, filter_decay;
		};
		constexpr Voice voices[] {
			{ 6, 63, 0, 130, 20, 8, 0, 128, 0, 20, 200, 12, 0, 0, 0, 45, 16 },
			{ 4, 63, 0, 70, 180, 30, 0, 128, 0, 16, 145, 10, 0, 0, 0, 160, 12 },
			{ 1, 63, 0, 205, 50, 20, 0, 128, 1, 10, 215, 15, 20, 18, 12, 0, 0 },
			{ 5, 63, 0, 150, 15, 0, 0, 128, 45, 35, 185, 60, 110, 0, 80, 0, 0 },
			{ 6, 63, 5, 255, 0, 0, 1, 135, 0, 28, 0, 30, 20, 35, 75, 0, 0 },
			{ 0, 15, 0, 220, 30, 20, 0, 128, 0, 10, 0, 8, 0, 0, 0, 0, 0 },
			{ 5, 63, 0, 190, 10, 5, 1, 128, 2, 8, 220, 18, 65, 0, 25, 0, 0 },
			{ 4, 63, 0, 90, 130, 18, 0, 128, 0, 14, 0, 10, 0, 12, 0, 155, 12 },
			{ 8, 31, 2, 210, 80, 0, 0, 128, 0, 3, 0, 3, 0, 0, 0, 0, 0 },
			{ 4, 63, 0, 90, 70, 0, 0, 128, 35, 40, 190, 45, 65, 25, 55, 100,
			    75 },
			{ 6, 63, 0, 180, 0, 0, 0, 128, 12, 12, 200, 20, 0, 0, 20, 0, 0 },
			{ 2, 31, 0, 200, 55, 24, 0, 128, 0, 6, 225, 15, 25, 45, 18, 0, 0 },
			{ 6, 63, 5, 255, 0, 0, 0, 128, 0, 12, 230, 8, 0, 0, 0, 0, 0 },
			{ 5, 63, 0, 85, 95, 12, 0, 128, 0, 22, 160, 12, 0, 0, 0, 100, 22 },
			{ 4, 63, 0, 120, 40, 35, 1, 112, 0, 18, 210, 15, 75, 0, 0, 65, 20 },
			{ 2, 31, 0, 110, 35, 15, 0, 128, 0, 15, 200, 8, 0, 0, 0, 70, 15 },
			{ 6, 63, 0, 100, 10, 70, 0, 128, 0, 10, 240, 8, 0, 0, 0, 0, 0 },
			{ 4, 31, 0, 35, 210, 30, 0, 128, 0, 9, 100, 6, 0, 0, 0, 220, 9 },
			{ 1, 63, 0, 75, 25, 8, 0, 128, 0, 20, 220, 14, 0, 0, 0, 40, 20 },
			{ 7, 63, 0, 110, 110, 40, 2, 170, 0, 30, 190, 15, 0, 0, 0, 90, 30 },
			{ 4, 63, 0, 210, 25, 12, 0, 128, 0, 10, 230, 18, 30, 25, 20, 0, 0 },
			{ 0, 31, 5, 255, 0, 0, 0, 128, 0, 8, 220, 12, 0, 45, 15, 0, 0 },
			{ 4, 63, 0, 185, 70, 25, 3, 155, 0, 15, 200, 18, 15, 35, 20, 60,
			    15 },
			{ 5, 63, 5, 255, 0, 8, 0, 128, 2, 12, 210, 20, 25, 30, 20, 0, 0 },
			{ 2, 3, 5, 255, 0, 12, 0, 128, 0, 5, 230, 5, 0, 15, 0, 0, 0 },
			{ 1, 63, 2, 155, 95, 15, 0, 128, 3, 15, 215, 20, 0, 25, 25, 0, 0 },
			{ 6, 63, 5, 255, 0, 0, 1, 145, 8, 20, 190, 45, 80, 65, 70, 0, 0 },
			{ 3, 15, 0, 230, 15, 10, 0, 128, 0, 6, 220, 8, 0, 20, 0, 0, 0 },
			{ 5, 63, 0, 120, 10, 0, 0, 128, 95, 60, 190, 100, 150, 35, 130, 0,
			    0 },
			{ 4, 63, 0, 55, 35, 0, 0, 128, 75, 65, 200, 90, 90, 0, 95, 35,
			    100 },
			{ 7, 127, 1, 140, 10, 0, 0, 128, 100, 60, 170, 110, 100, 40, 150, 0,
			    0 },
			{ 1, 63, 0, 130, 25, 0, 0, 128, 55, 45, 180, 75, 130, 20, 80, 0,
			    0 },
			{ 6, 63, 5, 255, 0, 0, 3, 155, 70, 50, 180, 95, 110, 55, 140, 0,
			    0 },
			{ 5, 15, 0, 100, 10, 10, 0, 128, 45, 40, 200, 65, 85, 15, 55, 0,
			    0 },
			{ 4, 127, 0, 65, 80, 15, 2, 110, 120, 50, 240, 110, 70, 0, 100, 0,
			    0 },
			{ 6, 63, 2, 120, 30, 0, 2, 145, 80, 40, 210, 100, 120, 45, 140, 0,
			    0 },
			{ 5, 63, 0, 180, 10, 0, 0, 128, 0, 45, 35, 30, 10, 0, 35, 45, 20 },
			{ 6, 15, 5, 255, 0, 0, 2, 140, 0, 35, 0, 25, 0, 15, 45, 0, 0 },
			{ 2, 63, 0, 145, 65, 12, 0, 128, 0, 18, 20, 8, 0, 0, 10, 85, 12 },
			{ 6, 63, 5, 255, 0, 0, 2, 128, 4, 8, 245, 15, 25, 0, 35, 0, 0 },
			{ 5, 63, 0, 175, 10, 5, 2, 135, 0, 10, 230, 12, 75, 0, 20, 0, 0 },
			{ 6, 63, 0, 155, 0, 0, 0, 128, 18, 15, 210, 25, 10, 0, 45, 0, 0 },
			{ 1, 63, 0, 135, 35, 5, 0, 128, 8, 20, 210, 18, 0, 0, 25, 0, 0 },
			{ 4, 63, 0, 145, 40, 12, 0, 128, 12, 25, 190, 22, 40, 0, 25, 75,
			    25 },
			{ 5, 63, 0, 125, 25, 0, 0, 128, 0, 20, 0, 12, 0, 15, 25, 55, 10 },
			{ 4, 63, 0, 175, 90, 8, 2, 150, 0, 22, 0, 18, 0, 45, 35, 70, 10 },
			{ 6, 63, 5, 255, 0, 0, 1, 140, 0, 42, 0, 35, 25, 35, 55, 0, 0 },
			{ 0, 7, 5, 255, 0, 0, 0, 128, 0, 12, 0, 5, 0, 25, 0, 0, 0 },
			{ 8, 63, 2, 125, 35, 15, 0, 128, 0, 12, 0, 5, 0, 0, 10, 0, 0 },
			{ 8, 31, 1, 220, 10, 0, 0, 128, 0, 2, 0, 2, 0, 0, 0, 0, 0 },
			{ 8, 63, 1, 185, 15, 0, 0, 128, 0, 24, 0, 12, 0, 0, 15, 0, 0 },
			{ 8, 63, 2, 160, 65, 20, 0, 128, 0, 8, 0, 12, 0, 10, 30, 0, 0 },
			{ 8, 127, 0, 100, 55, 0, 0, 128, 100, 90, 100, 100, 40, 30, 100, 80,
			    120 },
			{ 4, 31, 0, 45, 220, 20, 1, 180, 0, 30, 0, 25, 0, 60, 50, 210, 35 },
			{ 7, 7, 2, 145, 130, 30, 3, 180, 8, 40, 100, 30, 0, 25, 25, 0, 0 },
			{ 8, 127, 0, 65, 15, 0, 0, 128, 120, 100, 180, 120, 70, 0, 130, 45,
			    110 },
		};
		auto const &v { voices[index] };
		auto &p { instrument.parameters };
		struct ParameterValue {
			usize index;
			u8 value;
		};
		ParameterValue const values[] {
			{ 0, v.shape },
			{ 1, v.size },
			{ 2, v.filter },
			{ 3, v.cutoff },
			{ 4, v.resonance },
			{ 6, v.chorus },
			{ 7, v.delay },
			{ 8, v.reverb },
			{ 9, v.multiply },
			{ 10, v.warp },
			{ 13, v.drive },
		};
		for (auto const &value : values)
			p.set(value.index, value.value);
		set_envelope(
		    instrument.mods[0], v.attack, v.decay, v.sustain, v.release);
		if (v.filter_env)
			instrument.mods[1]
			    = InstrumentMod { .type = static_cast<u8>(ModType::Ahd),
				      .target = static_cast<u8>(ModTarget::Cutoff),
				      .depth = v.filter_env,
				      .attack = 0,
				      .hold = 0,
				      .decay = v.filter_decay };
	}

	static void configure_matrix(Instrument &instrument, usize index)
	{
		struct Voice {
			u8 algorithm, ratio[6], level[6], attack, decay, sustain, release;
			u8 mod_decay, mod_sustain, filter, cutoff, resonance, chorus, delay,
			    reverb;
		};
		constexpr Voice voices[] {
			{ 4, { 1, 1, 2, 3, 1, 1 }, { 220, 175, 115, 95, 0, 0 }, 0, 45, 35,
			    28, 32, 0, 5, 255, 0, 18, 0, 28 },
			{ 1, { 1, 1, 1, 1, 1, 1 }, { 245, 220, 0, 0, 0, 0 }, 0, 20, 170, 12,
			    15, 80, 0, 125, 55, 0, 0, 0 },
			{ 22, { 1, 2, 3, 4, 5, 7 }, { 235, 190, 175, 130, 110, 90 }, 0, 100,
			    0, 55, 65, 0, 5, 255, 0, 0, 30, 85 },
			{ 39, { 1, 2, 3, 4, 5, 6 }, { 215, 85, 55, 35, 25, 15 }, 75, 45,
			    190, 85, 45, 190, 0, 165, 15, 110, 0, 85 },
			{ 39, { 1, 2, 3, 4, 5, 6 }, { 230, 120, 65, 40, 22, 12 }, 2, 12,
			    220, 18, 12, 220, 0, 210, 10, 65, 0, 25 },
			{ 4, { 1, 4, 3, 7, 1, 1 }, { 230, 160, 100, 125, 0, 0 }, 0, 28, 0,
			    18, 18, 0, 0, 195, 15, 0, 0, 30 },
			{ 23, { 1, 1, 2, 1, 2, 1 }, { 240, 150, 100, 160, 100, 120 }, 18,
			    28, 185, 25, 22, 130, 0, 185, 30, 25, 0, 30 },
			{ 4, { 1, 3, 2, 5, 1, 1 }, { 230, 160, 140, 180, 0, 0 }, 0, 35, 0,
			    30, 22, 0, 5, 255, 0, 20, 45, 75 },
			{ 24, { 1, 5, 7, 9, 11, 13 }, { 230, 170, 150, 130, 110, 95 }, 0,
			    35, 0, 20, 18, 0, 1, 90, 25, 0, 0, 40 },
			{ 39, { 1, 2, 3, 4, 5, 6 }, { 220, 80, 45, 25, 15, 10 }, 55, 30,
			    200, 75, 30, 200, 0, 170, 5, 100, 0, 100 },
			{ 1, { 1, 1, 1, 1, 1, 1 }, { 245, 95, 0, 0, 0, 0 }, 0, 18, 230, 8,
			    18, 35, 5, 255, 0, 0, 0, 0 },
			{ 1, { 1, 2, 1, 1, 1, 1 }, { 235, 210, 0, 0, 0, 0 }, 0, 25, 180, 12,
			    12, 25, 0, 160, 25, 0, 0, 0 },
			{ 3, { 1, 1, 2, 3, 1, 1 }, { 240, 180, 100, 65, 0, 0 }, 0, 20, 160,
			    10, 12, 40, 0, 135, 100, 0, 0, 0 },
			{ 5, { 1, 2, 3, 5, 1, 1 }, { 230, 150, 100, 90, 0, 0 }, 0, 18, 200,
			    10, 18, 90, 0, 150, 20, 0, 0, 0 },
			{ 1, { 1, 1, 1, 1, 1, 1 }, { 240, 65, 0, 0, 0, 0 }, 2, 20, 210, 15,
			    20, 60, 5, 255, 0, 0, 0, 0 },
			{ 2, { 1, 2, 1, 1, 1, 1 }, { 235, 90, 0, 0, 0, 0 }, 0, 15, 220, 10,
			    15, 220, 0, 160, 10, 0, 0, 0 },
			{ 4, { 1, 3, 2, 5, 1, 1 }, { 230, 190, 90, 120, 0, 0 }, 0, 22, 15,
			    12, 10, 0, 5, 255, 0, 0, 0, 15 },
			{ 4, { 1, 1, 1, 4, 1, 1 }, { 220, 100, 110, 75, 0, 0 }, 0, 60, 65,
			    40, 25, 0, 5, 255, 0, 35, 0, 45 },
			{ 11, { 1, 2, 1, 3, 2, 5 }, { 230, 155, 125, 110, 75, 80 }, 0, 50,
			    45, 35, 20, 0, 5, 255, 0, 25, 0, 35 },
			{ 4, { 1, 4, 2, 7, 1, 1 }, { 220, 115, 80, 95, 0, 0 }, 0, 30, 0, 22,
			    15, 0, 5, 255, 0, 0, 15, 35 },
			{ 7, { 1, 1, 2, 2, 3, 4 }, { 230, 150, 130, 100, 80, 60 }, 0, 55,
			    35, 35, 20, 0, 0, 210, 10, 0, 0, 30 },
			{ 4, { 1, 3, 2, 7, 1, 1 }, { 225, 90, 100, 110, 0, 0 }, 0, 65, 0,
			    45, 40, 0, 5, 255, 0, 20, 25, 65 },
			{ 39, { 1, 2, 3, 4, 6, 8 }, { 210, 110, 70, 50, 30, 20 }, 3, 8, 240,
			    25, 8, 240, 5, 255, 0, 20, 0, 65 },
			{ 39, { 1, 2, 3, 4, 5, 8 }, { 210, 140, 95, 65, 30, 25 }, 0, 8, 230,
			    15, 8, 230, 5, 255, 0, 45, 0, 15 },
			{ 6, { 1, 2, 3, 2, 1, 1 }, { 210, 110, 75, 90, 0, 0 }, 0, 12, 225,
			    18, 12, 140, 0, 190, 10, 35, 0, 20 },
			{ 1, { 1, 2, 1, 1, 1, 1 }, { 230, 45, 0, 0, 0, 0 }, 20, 15, 220, 30,
			    20, 30, 5, 255, 0, 0, 0, 45 },
			{ 1, { 1, 1, 1, 1, 1, 1 }, { 230, 145, 0, 0, 0, 0 }, 10, 20, 200,
			    20, 20, 120, 0, 185, 20, 0, 0, 20 },
			{ 5, { 1, 1, 2, 3, 1, 1 }, { 230, 170, 85, 60, 0, 0 }, 8, 20, 200,
			    20, 25, 145, 0, 205, 15, 0, 0, 25 },
			{ 4, { 1, 1, 2, 1, 1, 1 }, { 225, 105, 85, 80, 0, 0 }, 25, 35, 190,
			    40, 30, 75, 0, 155, 10, 20, 0, 45 },
			{ 11, { 1, 1, 2, 2, 3, 3 }, { 215, 120, 95, 85, 55, 70 }, 45, 40,
			    210, 65, 40, 100, 0, 185, 15, 120, 0, 75 },
			{ 39, { 1, 2, 3, 5, 7, 9 }, { 205, 70, 45, 30, 20, 12 }, 100, 60,
			    190, 110, 60, 190, 5, 255, 0, 110, 40, 130 },
			{ 5, { 1, 1, 2, 3, 1, 1 }, { 215, 105, 80, 50, 0, 0 }, 80, 60, 210,
			    100, 65, 80, 0, 95, 35, 100, 0, 100 },
			{ 11, { 1, 3, 2, 5, 3, 7 }, { 205, 85, 90, 65, 50, 55 }, 70, 55,
			    180, 95, 55, 40, 5, 255, 0, 100, 45, 120 },
			{ 39, { 1, 2, 3, 4, 5, 6 }, { 220, 90, 50, 30, 20, 10 }, 120, 60,
			    240, 120, 60, 240, 0, 125, 10, 80, 0, 90 },
			{ 1, { 1, 2, 1, 1, 1, 1 }, { 235, 165, 0, 0, 0, 0 }, 0, 12, 220, 20,
			    15, 120, 5, 255, 0, 25, 30, 20 },
			{ 5, { 1, 2, 3, 4, 1, 1 }, { 235, 220, 160, 110, 0, 0 }, 0, 10, 220,
			    18, 12, 170, 0, 220, 50, 0, 35, 15 },
			{ 2, { 1, 2, 1, 1, 1, 1 }, { 230, 65, 0, 0, 0, 0 }, 4, 12, 220, 25,
			    12, 220, 5, 255, 0, 30, 40, 30 },
			{ 3, { 1, 3, 5, 7, 1, 1 }, { 225, 130, 95, 80, 0, 0 }, 2, 25, 190,
			    30, 30, 90, 2, 160, 50, 0, 50, 50 },
			{ 1, { 1, 5, 1, 1, 1, 1 }, { 230, 150, 0, 0, 0, 0 }, 0, 10, 0, 5, 5,
			    0, 0, 175, 10, 0, 0, 15 },
			{ 4, { 1, 3, 2, 5, 1, 1 }, { 230, 125, 80, 95, 0, 0 }, 0, 35, 0, 22,
			    12, 0, 5, 255, 0, 0, 15, 30 },
			{ 11, { 1, 5, 2, 7, 3, 11 }, { 225, 170, 100, 130, 75, 100 }, 0, 55,
			    0, 35, 30, 0, 5, 255, 0, 0, 20, 60 },
			{ 4, { 1, 7, 2, 11, 1, 1 }, { 230, 170, 110, 140, 0, 0 }, 0, 110, 0,
			    70, 70, 0, 5, 255, 0, 0, 20, 90 },
			{ 1, { 3, 7, 1, 1, 1, 1 }, { 225, 150, 0, 0, 0, 0 }, 0, 45, 0, 30,
			    25, 0, 5, 255, 0, 0, 25, 55 },
			{ 7, { 1, 3, 5, 7, 9, 11 }, { 220, 160, 130, 110, 90, 70 }, 3, 100,
			    0, 80, 50, 0, 0, 160, 20, 0, 0, 100 },
			{ 1, { 2, 9, 1, 1, 1, 1 }, { 235, 200, 0, 0, 0, 0 }, 0, 5, 0, 3, 3,
			    0, 5, 255, 0, 0, 0, 10 },
			{ 3, { 5, 7, 11, 13, 1, 1 }, { 220, 210, 180, 150, 0, 0 }, 0, 5, 0,
			    3, 4, 0, 1, 180, 10, 0, 0, 0 },
			{ 7, { 3, 5, 7, 11, 13, 17 }, { 220, 200, 150, 130, 110, 90 }, 0,
			    45, 0, 30, 30, 0, 1, 155, 10, 0, 0, 35 },
			{ 3, { 1, 2, 5, 9, 1, 1 }, { 240, 220, 170, 120, 0, 0 }, 0, 20, 0,
			    12, 8, 0, 5, 255, 0, 0, 50, 30 },
			{ 11, { 1, 7, 2, 9, 3, 13 }, { 210, 150, 90, 120, 60, 80 }, 0, 90,
			    0, 90, 60, 0, 5, 255, 0, 70, 80, 130 },
			{ 4, { 1, 5, 2, 3, 1, 1 }, { 210, 75, 90, 65, 0, 0 }, 12, 55, 30,
			    60, 40, 0, 0, 145, 10, 90, 45, 90 },
		};
		auto const &v { voices[index] };
		auto &p { instrument.parameters };
		MatrixFM::apply_preset(p, v.algorithm);
		p.set(MatrixFMVoice::quality_index, 1);
		p.set(1, 255);
		p.set(3, v.filter);
		p.set(4, v.cutoff);
		p.set(5, v.resonance);
		p.set(7, v.chorus);
		p.set(8, v.delay);
		p.set(9, v.reverb);
		for (int op { }; op < 6; ++op) {
			int const base { MatrixFMVoice::operator_base
				+ op * MatrixFMVoice::operator_stride };
			int const envelope { MatrixFMVoice::envelope_base + op * 4 };
			bool const carrier { p.get(base + 4) != 0 };
			p.set(base + 1, v.ratio[op]);
			p.set(base + 3, v.level[op]);
			p.set(envelope,
			    carrier ? v.attack : static_cast<u8>(v.attack / (op + 1)));
			p.set(envelope + 1,
			    carrier ? v.decay
			            : static_cast<u8>(v.mod_decay / (1 + op % 3)));
			p.set(envelope + 2, carrier ? v.sustain : v.mod_sustain);
			p.set(envelope + 3,
			    carrier ? v.release : static_cast<u8>(v.release / 2));
			if (index == 3 || index == 9 || (index >= 29 && index <= 33)) {
				p.set(base + 2,
				    static_cast<u8>(128 + (op % 2 ? -1 : 1) * (3 + op * 3)));
				if (carrier && op)
					p.set(envelope, static_cast<u8>(v.attack + op * 4));
			}
			if (op == 0 && (index == 10 || index == 14 || index == 15))
				p.set(base + 1, 0);
			if (op == 0 && (index == 12 || index == 35))
				p.set(base, 2);
			if (op == 0 && (index == 4 || index == 23 || index == 34))
				p.set(base, 3);
			if (op == 0 && (index == 25 || index == 36 || index == 38))
				p.set(base, 1);
			if (op == 0 && (index == 45 || index == 46))
				p.set(base, 5);
			if (index == 45 || index == 46) {
				if (carrier) {
					p.set(base, op == 0 ? 5 : 3);
					p.set(base + 3, op == 0 ? 255 : 100);
					p.set(envelope + 1, index == 45 ? 28 : 65);
					p.set(envelope + 3, index == 45 ? 12 : 35);
				}
				p.set(4, index == 45 ? 165 : 145);
			}
			if (carrier && index == 44)
				p.set(envelope + 1, 15);
			if (op == 1 && (index == 8 || (index >= 40 && index <= 47))) {
				p.set(base + 7, 1);
				p.set(base + 1, static_cast<u8>(31 + (index - 8) * 4));
			}
			for (int dest { }; dest < 6; ++dest) {
				int const route { MatrixFMVoice::matrix_base + op * 6 + dest };
				if (p.get(route)) {
					int const depth { op == dest ? 55 + v.resonance / 3
						                         : 45 + v.level[op] / 2
						        + (dest % 3) * 12 + v.mod_sustain / 5 };
					p.set(route, static_cast<u8>(depth));
				}
			}
		}
	}

	auto seed(AppData &data, usize type, bool old_seeded, bool upgrade) -> bool
	{
		auto const type_name { data.instrument_types[type] };
		auto const names { type_name.presets.names
			    ? type_name.presets.names()
			    : CL::Span<CL::StringView const> { } };
		if (!has_factory_presets(type_name) || names.size() == 0)
			return true;
		CL::Box<ProjectData> project { data.instrument_types };
		auto &instrument { project->instruments[0] };
		instrument.type = type;
		bool success { true };
		usize const first {
			upgrade || !old_seeded ? 0u : type_name.presets.old_count
		};
		for (usize i { first }; i < names.size(); ++i) {
			instrument.parameters.reset(data.instrument_types[type].parameters);
			instrument.mods = { };
			instrument.name = CL::FixedString<12>(names[i]);
			// Use a stable index so display names are not constrained by
			// project filenames.
			auto const filename { CL::format("F2{:02X}", i) };
			project->project_name = CL::FixedString<12>(filename.view());
			type_name.presets.configure(instrument, i);
			if (upgrade) {
				auto const path { ProjectIO::target_path(
					*project, m_directory) };
				auto const exists { CL::fs::exists(path.view()) };
				if (exists.is_err()) {
					success = false;
					continue;
				}
				if (!*exists)
					continue; // Respect deleted factory presets.
			}
			auto const result { ProjectIO::save(
				*project, m_directory, upgrade) };
			if (result != ProjectIO::SaveResult::Saved
			    && result != ProjectIO::SaveResult::Exists)
				success = false;
		}
		if (!success)
			m_error = "Some factory presets could not be saved";
		return success;
	}

	void refresh(AppData const &data)
	{
		m_entries.clear();
		auto const &instrument { data.project.instruments[m_id.value] };
		auto const type_name { data.instrument_types[instrument.type] };
		auto const names {
			type_name.presets.names ? type_name.presets.names()
			                        : CL::Span<CL::StringView const> { },
		};
		auto directory { CL::fs::read_dir(m_directory.view()) };
		if (directory.is_ok()) {
			while (auto next { directory->next() }) {
				if (next->is_err())
					break;
				auto item { CL::move(next->unwrap()) };
				auto extension { item.path.view().file_extension() };
				if (!extension
				    || !extension->equals_ignore_case(CL::StringView("prj")))
					continue;
				auto file { item.file_name() };
				if (file.size() <= 5)
					continue;
				if (file.data()[0] == 'U') {
					m_entries.push(Entry {
					    .name = CL::String(file.substring(1, file.size() - 5)),
					    .path = CL::move(item.path) });
				} else if (has_factory_presets(type_name) && file.size() == 8
				    && file.data()[0] == 'F' && file.data()[1] == '2') {
					auto number { CL::from_chars<u8>(
						file.substring(2, 2), 16) };
					if (number.is_ok() && *number < names.size())
						m_entries.push(
						    Entry { .name = CL::String(names[*number]),
						        .path = CL::move(item.path) });
				}
			}
		}
		if (type_name.soundfont_programs) {
			if (!instrument.sample.soundfont.get()) {
				if (m_error.is_empty())
					m_error = "Load an SF2 file or a saved preset";
			} else {
				auto const &names { instrument.sample.soundfont_program_names };
				for (usize i { }; i < names.size(); ++i) {
					auto label { !names[i].is_empty()
						    ? CL::String(names[i])
						    : CL::format("Program {:02X}", i) };
					m_entries.push(Entry { .name = CL::move(label),
					    .path = { },
					    .soundfont = true,
					    .program = static_cast<u8>(i) });
				}
			}
		}
		for (usize i { 1 }; i < m_entries.size(); ++i)
			for (usize j { i };
			    j > 0 && m_entries[j].name < m_entries[j - 1].name; --j)
				CL::swap(m_entries[j], m_entries[j - 1]);
	}

	auto add_current(AppData &data) -> bool
	{
		if (m_directory.is_empty())
			return false;
		auto const &source { data.project.instruments[m_id.value] };
		CL::Box<ProjectData> project { data.instrument_types };
		auto &target { project->instruments[0] };
		target.type = source.type;
		target.name = source.name;
		target.transpose = source.transpose;
		target.table_tick = source.table_tick;
		target.table_fx_rates = source.table_fx_rates;
		target.table = source.table;
		target.mods = source.mods;
		target.sample_path = source.sample_path;
		target.parameters.reset(data.instrument_types[source.type].parameters);
		for (usize i { }; i < source.parameters.size(); ++i)
			target.parameters.set(i, source.parameters.get(i));
		char stem[8];
		usize length { };
		for (usize i { }; i < source.name.size() && length < sizeof(stem);
		    ++i) {
			char const c { source.name.data()[i] };
			if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z')
			    || (c >= '0' && c <= '9'))
				stem[length++] = c;
		}
		CL::StringView const prefix { length ? CL::StringView(stem, length)
			                                 : CL::StringView("Preset") };
		for (unsigned n { 1 }; n <= 255; ++n) {
			auto const label { CL::format("U{}-{:02X}", prefix, n) };
			project->project_name = CL::FixedString<12>(label.view());
			auto const result { ProjectIO::save(*project, m_directory, false) };
			if (result == ProjectIO::SaveResult::Saved)
				return true;
			if (result != ProjectIO::SaveResult::Exists)
				return false;
		}
		return false;
	}

	auto preview(AppData &data, AudioEngine &audio, Entry const &entry) -> bool
	{
		auto const &current { data.project.instruments[m_id.value] };
		if (entry.soundfont) {
			Instrument candidate;
			candidate.type = current.type;
			candidate.mods = current.mods;
			candidate.parameters.reset(
			    data.instrument_types[current.type].parameters);
			for (usize i { }; i < current.parameters.size(); ++i)
				candidate.parameters.set(i, current.parameters.get(i));
			candidate.parameters.set(0, entry.program);
			candidate.sample = current.sample;
			audio.preview_preset(CL::move(candidate), m_id);
			return true;
		}
		CL::Box<ProjectData> project { data.instrument_types };
		if (!ProjectIO::load(*project, data.instrument_types, entry.path))
			return false;
		auto &candidate { project->instruments[0] };
		if (candidate.type != current.type)
			return false;
		audio.preview_preset(CL::move(candidate), m_id);
		return true;
	}

	auto load(AppData &data, CL::Path const &path) -> bool
	{
		CL::Box<ProjectData> project { data.instrument_types };
		if (!ProjectIO::load(*project, data.instrument_types, path))
			return false;
		auto &current { data.project.instruments[m_id.value] };
		auto &loaded { project->instruments[0] };
		if (current.type != loaded.type)
			return false;
		u64 const generation { current.sample.generation + 1 };
		if (project->project_name.size()
		    && project->project_name.data()[0] == 'F'
		    && loaded.sample_path.is_empty()) {
			loaded.sample_path = CL::move(current.sample_path);
			loaded.sample = CL::move(current.sample);
		}
		loaded.sample.generation = generation;
		current = CL::move(loaded);
		return true;
	}

	CL::Path m_directory;
	CL::ArrayList<Entry> m_entries;
	CL::String m_error;
	InstrumentId m_id;
	usize m_selected { }, m_scroll { };
	bool m_active { }, m_alt_pending { }, m_preview_held { },
	    m_preview_changed { };
};

auto matrix_preset_names() -> CL::Span<CL::StringView const>
{
	return PresetPicker::matrix_names();
}
void configure_matrix_preset(Instrument &instrument, usize index)
{
	PresetPicker::configure_matrix(instrument, index);
}

auto wave_preset_names() -> CL::Span<CL::StringView const>
{
	return PresetPicker::wave_names();
}
void configure_wave_preset(Instrument &instrument, usize index)
{
	PresetPicker::configure_wave(instrument, index);
}

auto prism_preset_names() -> CL::Span<CL::StringView const>
{
	return PresetPicker::prism_names();
}
void configure_prism_preset(Instrument &instrument, usize index)
{
	PresetPicker::configure_prism(instrument, index);
}

} // namespace HexKit

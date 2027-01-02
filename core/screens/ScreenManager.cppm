export module HexKit:ScreenManager;

import CommonLib;
import smath;

import :AppData;
import :Backend;
import :Config;
import :Font;
import :InputManager;
import :Renderer;
import :Screen;
import :ScreenNavigation;

export namespace HexKit {

class ScreenManager {
public:
	template<typename Page> auto add_screen() -> Page &
	{
		return m_navigation.add_screen<Page>();
	}

	template<typename From, typename To>
	void add_transition(From &from, Direction direction, To &to, auto provider)
	{
		m_navigation.add_transition(from, direction, to, provider);
	}

	void add_transition(Screen &from, Direction direction, Screen &to)
	{
		m_navigation.add_transition(from, direction, to);
	}

	void add_return_transition(Screen &from, Direction direction, Screen &to)
	{
		m_navigation.add_return_transition(from, direction, to);
	}

	auto playback_request(AppData const &data) const -> PlaybackRequest
	{
		return m_navigation.active().screen()
		    ? m_navigation.active().screen()->playback_request(data)
		    : PlaybackRequest { };
	}

	void tick(ScreenContext &ctx)
	{
		auto const previous { m_navigation.active() };
		auto const draw_page { update(ctx) };
		if (!m_navigation.active().screen())
			return;

		if (previous.screen() != m_navigation.active().screen()) {
			ctx.input.mark_page_changed();
			m_outgoing_page = m_last_page;
			m_transition_started = ctx.t;
			m_transition_x = (m_navigation.active().column > previous.column)
			    - (m_navigation.active().column < previous.column);
			m_transition_y = (m_navigation.active().row > previous.row)
			    - (m_navigation.active().row < previous.row);
			if (m_transition_x)
				m_transition_y = 0;
			m_transitioning = m_has_page;
			ctx.cursor_animation.positioned = false;
			ctx.cursor_animation.selection_visible = false;
		}

		if (draw_page)
			m_navigation.active().screen()->tick(ctx);

		animate_page(ctx);
	}

	auto update(ScreenContext &ctx) -> bool
	{
		ctx.data.sidebar_hidden = false;
		ctx.data.screen_chrome_hidden = false;
		if (!m_navigation.active().screen())
			return false;

		auto &screen { *m_navigation.active().screen() };
		if (screen.modal_active())
			return true;
		if (ctx.input.pressed(&InputState::enter)
		    && !ctx.input.held(&InputState::mod)
		    && !ctx.input.held(&InputState::alt)) {
			if (auto selected { screen.pool_selection() }; selected.is_some()) {
				ctx.data.focused_instrument = *selected;

				m_navigation.return_to_instrument_editor();

				if (auto *id { m_navigation.active()
				            .entry->screen->instrument_focus() })
					*id = *selected;
				return false;
			}
		}

		if (auto *id { screen.instrument_focus() }; id
		    && ctx.input.held(&InputState::alt)
		    && !ctx.input.held(&InputState::mod)
		    && !ctx.input.held(&InputState::enter)) {
			int delta { };
			if (ctx.input.repeated(&InputState::left))
				delta = -1;
			if (ctx.input.repeated(&InputState::right))
				delta = 1;
			if (ctx.input.repeated(&InputState::up))
				delta = -16;
			if (ctx.input.repeated(&InputState::down))
				delta = 16;
			id->value = static_cast<u8>(
			    CL::Math::clamp(int(id->value) + delta, 0, 254));
			ctx.data.focused_instrument = *id;
		}

		if (ctx.input.held(&InputState::mod)
		    && !ctx.input.held(&InputState::enter)
		    && !ctx.input.held(&InputState::alt)) {
			static constexpr CL::Array<bool InputState::*, 4> buttons {
				&InputState::up,
				&InputState::down,
				&InputState::left,
				&InputState::right,
			};

			for (unsigned i { }; i < buttons.size(); ++i) {
				if (ctx.input.pressed(buttons[i])) {
					m_navigation.move(static_cast<Direction>(i), ctx.data);
					break;
				}
			}
		}
		return true;
	}

	void draw_meter(Renderer &renderer, smath::Vec2 origin, float left_level,
	    float right_level) const
	{
		float const levels[] { left_level, right_level };
		for (int channel { }; channel < 2; ++channel) {
			for (int segment { }; segment < 12; ++segment) {
				float const threshold { static_cast<float>(segment + 1)
					/ 12.f };
				bool const lit { levels[channel]
					>= (segment == 11 ? .90f : threshold * threshold) };
				auto color { CL::Color<>(0x242424ffu) };
				if (lit) {
					if (segment < 9)
						color = CL::Color<>(0x10b600ffu);
					else if (segment < 11)
						color = CL::Color<>(0xe8c400ffu);
					else
						color = CL::Color<>(0xff3333ffu);
				}
				renderer.draw_rectangle(color,
				    { origin.x() + segment * 3.f, origin.y() + channel * 4.f },
				    { 2.f, 3.f });
			}
		}
	}

	void draw_title(Renderer &renderer, Font const &font, smath::Vec2 origin,
	    CL::Color<> text_color) const
	{
		if (!m_navigation.active().screen())
			return;

		auto const &screen { *m_navigation.active().screen() };
		auto const title { screen.name() };
		renderer.draw_string(text_color, font, title, origin);

		if (auto const id { screen.identifier() }; id.is_some()) {
			static constexpr char digits[] { "0123456789ABCDEF" };
			char const label[] { digits[*id >> 4], digits[*id & 0xf] };
			float const x {
				origin.x() + renderer.measure_string(title).x() + 8,
			};
			renderer.draw_string(text_color, font,
			    CL::StringView(label, sizeof(label)), { x, origin.y() });
		}
	}

	void draw_minimap(Renderer &renderer, Font const &font, smath::Vec2 origin,
	    CL::Color<> text_color, CL::Color<> selection_color) const
	{
		auto const layout { m_navigation.minimap_layout() };

		for (auto const &frame : layout.iter()) {
			auto const &screen { *frame.screen() };
			renderer.draw_glyph(frame.screen() == m_navigation.active().screen()
			        ? selection_color
			        : text_color,
			    font, static_cast<unsigned char>(screen.shorthand()),
			    { origin.x() + 8.f * frame.column,
			        origin.y() + 8.f * frame.row });
		}
	}

	void draw_keyboard(Renderer &renderer, Font const &font,
	    AppData const &data, smath::Vec2 minimap_origin, CL::Color<> foreground,
	    CL::Color<> muted_foreground, CL::Color<> background,
	    CL::Color<> accent, float left_level, float right_level) const
	{
		if (!m_navigation.active().screen())
			return;

		auto note { m_navigation.active().screen()->selected_note(data) };
		if (data.playing) {
			note = CL::Option<u8> { };

			for (auto const &head : data.playheads.iter()) {
				if (head.sounding_note <= 127) {
					note = CL::Option<u8> { head.sounding_note };
					break;
				}
			}
		}

		auto const key_color {
			note.is_some() && *note <= 127 ? foreground : muted_foreground,
		};
		int const base {
			note.is_some() && *note <= 127 ? (*note / 12) * 12 : 60,
		};
		auto const selected_key {
			[&](int offset) {
			    if (!data.playing)
				    return note.is_some() && *note == base + offset;

			    // The keyboard spans one octave; fold sounding notes into it.
			    for (auto const &head : data.playheads.iter())
				    if (head.sounding_note <= 127
				        && head.sounding_note % 12 == offset)
					    return true;

			    return false;
			},
		};

		static constexpr int white_notes[] { 0, 2, 4, 5, 7, 9, 11 };
		static constexpr int black_notes[] { 1, 3, 6, 8, 10 };
		static constexpr int black_positions[] { 3, 8, 18, 23, 28 };
		int last_row { 0 };

		for (auto const &frame : m_navigation.minimap_layout().iter()) {
			if (frame.row > last_row)
				last_row = frame.row;
		}

		smath::Vec2 const keys {
			minimap_origin.x(),
			minimap_origin.y() + static_cast<float>(last_row * 8 + 16),
		};

		for (int i { }; i < 7; ++i) {
			bool const selected { selected_key(white_notes[i]) };
			smath::Vec2 const pos {
				keys.x() + static_cast<float>(i * 5),
				keys.y(),
			};
			smath::Vec2 const size { i == 6 ? 5.f : 6.f, 14 };
			if (selected)
				renderer.draw_rectangle(accent, pos, size);
			renderer.draw_rectangle_outline(
			    data.project.scale_contains(white_notes[i]) ? key_color
			                                                : muted_foreground,
			    pos, size);
		}

		for (int i { }; i < 5; ++i) {
			bool const selected { selected_key(black_notes[i]) };
			smath::Vec2 const pos {
				keys.x() + static_cast<float>(black_positions[i]),
				keys.y(),
			};
			renderer.draw_rectangle(
			    selected ? accent : background, pos, { 4, 8 });
			renderer.draw_rectangle_outline(
			    data.project.scale_contains(black_notes[i]) ? key_color
			                                                : muted_foreground,
			    pos, { 4, 8 });
		}

		draw_meter(
		    renderer, { keys.x(), keys.y() + 17.f }, left_level, right_level);

		static constexpr char names[] { "CCDDEFFGGAAB" };
		static constexpr char accidentals[] { "-#-#--#-#-#-" };

		for (int track { }; track < ProjectData::tracks; ++track) {
			auto const note { data.playheads[track].sounding_note };
			bool const active { note <= 127 };
			char label[] {
				static_cast<char>('1' + track),
				':',
				'-',
				'-',
				'-',
				'1',
			};
			usize length { 5 };
			if (active) {
				int const pitch { note % 12 }, octave { note / 12 - 1 };
				label[2] = names[pitch];
				label[3] = accidentals[pitch];
				label[4] = octave < 0 ? '-' : static_cast<char>('0' + octave);
				if (octave < 0)
					length = 6;
			}

			renderer.draw_string(active ? foreground : muted_foreground, font,
			    CL::StringView(label, length),
			    { minimap_origin.x() - 2.f, keys.y() + 28.f + track * 8.f });
		}
	}

private:
	void animate_page(ScreenContext &ctx)
	{
		if (!ctx.config.get_bool(InterfaceConfig::page_animations).unwrap())
			m_transitioning = false;

		if (m_transitioning) {
			auto const progress { CL::Math::clamp(
				(ctx.t - m_transition_started) / .18f, 0.f, 1.f) };
			auto const remaining { (1.f - progress) * (1.f - progress)
				* (1.f - progress) };
			ctx.renderer.slide_page(m_outgoing_page,
			    static_cast<int>(m_transition_x * SCREEN_W * remaining),
			    static_cast<int>(m_transition_y * (SCREEN_H - 56) * remaining));
			m_transitioning = progress < 1.f;
		}

		m_last_page = ctx.renderer.framebuffer();
		m_has_page = true;
	}

	ScreenNavigation m_navigation;
	Renderer::Framebuffer m_last_page { }, m_outgoing_page { };
	float m_transition_started { };
	int m_transition_x { }, m_transition_y { };
	bool m_has_page { }, m_transitioning { };
};
}

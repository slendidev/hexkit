export module HexKit:TextKeyboard;

import CommonLib;
import :Backend;
import :Screen;

export namespace HexKit {

struct TextKeyboard {
	struct FallingCharacter {
		char value { };
		usize position { };
		float started_at { };
		bool active { };
	};

	void open(CL::StringView title, CL::StringView value, bool filename)
	{
		m_title = CL::String(title);
		m_old = CL::String(value);
		m_length = CL::Math::min(value.size(), usize { 12 });
		for (usize i { }; i < m_length; ++i)
			m_value[i] = value.data()[i];
		m_position = 0;
		m_cursor_position = 0;
		m_typed_active = false;
		for (auto &character : m_falling)
			character.active = false;
		m_row = m_column = 0;
		m_shift = false;
		m_filename = filename;
		m_active = true;
		m_accepted = false;
	}

	auto active() const -> bool { return m_active; }
	auto accepted() const -> bool { return m_accepted; }
	auto value() const -> CL::StringView { return { m_value, m_length }; }
	enum class PressSound { None, Tap, Type, Backspace };

	auto press_sound() const -> PressSound { return m_press_sound; }

	void tick(ScreenContext &ctx)
	{
		m_press_sound = PressSound::None;
		auto const &input { ctx.input };
		if (input.pressed(&InputState::alt)) {
			m_active = false;
			return;
		}

		if (input.repeated(&InputState::left))
			m_column = (m_column + 9) % 10;
		if (input.repeated(&InputState::right))
			m_column = (m_column + 1) % 10;
		if (input.repeated(&InputState::up))
			m_row = (m_row + 4) % 5;
		if (input.repeated(&InputState::down))
			m_row = (m_row + 1) % 5;

		if (input.pressed(&InputState::enter)) {
			if (m_row == 4 && m_column == 0) {
				m_shift = !m_shift;
				m_press_sound = PressSound::Tap;
			} else if (m_row == 4 && m_column == 6) {
				if (m_position > 0) {
					--m_position;
					m_press_sound = PressSound::Tap;
				}
			} else if (m_row == 4 && m_column == 7) {
				if (m_position < m_length && m_position < 12) {
					++m_position;
					m_press_sound = PressSound::Tap;
				}
			} else if (m_row == 4 && m_column == 8) {
				if (m_position > 0) {
					--m_position;
					auto &falling { m_falling[m_next_falling] };
					falling = { .value = m_value[m_position],
						.position = m_position,
						.started_at = ctx.t,
						.active = true };
					m_next_falling = (m_next_falling + 1) % 8;
					m_typed_active = false;
					for (auto i { m_position }; i + 1 < m_length; ++i)
						m_value[i] = m_value[i + 1];
					--m_length;
					m_press_sound = PressSound::Backspace;
				}
			} else if (m_row == 4 && m_column == 9) {
				m_press_sound = PressSound::Tap;
				m_accepted = true;
				m_active = false;
				return;
			} else {
				auto const c { key(m_row, m_column) };
				if (c && m_position < 12
				    && (!m_filename || valid_filename_char(c))) {
					m_press_sound = PressSound::Type;
					m_typed_position = m_position;
					m_typed_at = ctx.t;
					m_typed_active = true;
					m_value[m_position++] = c;
					m_length = CL::Math::max(m_length, m_position);
				}
			}
		}

		auto const draw_centered { [&](CL::StringView text, float y,
			                           CL::Color<> color) {
			ctx.renderer.draw_string(color, ctx.font, text,
			    {
			        (float(SCREEN_W) - ctx.renderer.measure_string(text).x())
			            / 2.f,
			        y,
			    });
		} };
		draw_centered(m_title.view(), 42, ctx.palette.foreground);
		draw_centered("Old", 66, ctx.palette.muted);
		draw_field(ctx, m_old.view(), 78);
		draw_centered("New", 98, ctx.palette.muted);
		draw_field(ctx, value(), 110, true);
		auto const animated {
			ctx.config.get_bool(InterfaceConfig::cursor_animations).unwrap()
		};
		m_cursor_position += (float(m_position) - m_cursor_position)
		    * ctx.cursor_animation_blend();
		auto const x { float((SCREEN_W - 96) / 2.f) + 8.f * m_cursor_position };
		ctx.renderer.put_line(ctx.palette.accent, { x, 120 }, { x + 7, 120 });

		for (auto &character : m_falling) {
			auto const age { ctx.t - character.started_at };
			if (!character.active)
				continue;
			if (!animated || age >= 0.6f) {
				character.active = false;
				continue;
			}
			auto const progress { age / 0.6f };
			ctx.renderer.draw_string(
			    ctx.palette.foreground.fade(1.f - progress), ctx.font,
			    CL::StringView(&character.value, 1),
			    { float((SCREEN_W - 96) / 2.f) + 8.f * character.position,
			        110.f + 24.f * progress * progress });
		}

		for (int row { }; row < 5; ++row) {
			for (int column { }; column < 10; ++column) {
				char const c { key(row, column) };
				CL::StringView label { &c, 1 };
				if (row == 4 && column == 0)
					label = "^";
				else if (row == 4 && column == 6)
					label = "[";
				else if (row == 4 && column == 7)
					label = "]";
				else if (row == 4 && column == 8)
					label = "<";
				else if (row == 4 && column == 9)
					label = "+";
				else if (c == ' ')
					label = "~";
				else if (!c)
					continue;

				auto const pos {
					smath::Vec2 { float((SCREEN_W - 152) / 2.f) + column * 16.f,
					    142.f + row * 20.f },
				};
				auto const disabled {
					m_filename && c && !valid_filename_char(c),
				};
				ctx.renderer.draw_string(
				    disabled ? ctx.palette.muted : ctx.palette.foreground,
				    ctx.font, label, pos);
				if (row == m_row && column == m_column)
					ctx.draw_cursor(pos, { 8, 8 });
			}
		}
		if (m_row == 4) {
			CL::StringView action;
			if (m_column == 0)
				action = "Shift";
			else if (m_column == 1)
				action = "Space";
			else if (m_column == 6)
				action = "Move left";
			else if (m_column == 7)
				action = "Move right";
			else if (m_column == 8)
				action = "Backspace";
			else if (m_column == 9)
				action = "Done";
			draw_centered(action, 246, ctx.palette.muted);
		}
	}

private:
	static auto valid_filename_char(char c) -> bool
	{
		return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z')
		    || (c >= '0' && c <= '9') || c == '-' || c == '_';
	}

	auto key(int row, int column) const -> char
	{
		static constexpr char const *lower[] { "1234567890", "qwertyuiop",
			"asdfghjkl;", "zxcvbnm,./", "  -_=+[] " };
		static constexpr char const *upper[] { "!@#$%^&*()", "QWERTYUIOP",
			"ASDFGHJKL:", "ZXCVBNM<>?", "  -_{}|  " };
		if (row == 4 && (column == 0 || column >= 6))
			return 0;
		return (m_shift ? upper : lower)[row][column];
	}

	void draw_field(ScreenContext &ctx, CL::StringView value, float y,
	    bool animate = false) const
	{
		for (usize i { }; i < 12; ++i) {
			char const c { i < value.size() ? value.data()[i] : '-' };
			auto offset { 0.f };
			if (animate && m_typed_active && i == m_typed_position
			    && ctx.config.get_bool(InterfaceConfig::cursor_animations)
			        .unwrap()) {
				auto const progress { CL::Math::clamp(
					(ctx.t - m_typed_at) / 0.2f, 0.f, 1.f) };
				offset = -4.f * (1.f - progress);
			}
			ctx.renderer.draw_string(
			    i < value.size() ? ctx.palette.foreground : ctx.palette.muted,
			    ctx.font, CL::StringView(&c, 1),
			    { float((SCREEN_W - 96) / 2.f) + 8.f * i, y + offset });
		}
	}

	PressSound m_press_sound { PressSound::None };
	CL::String m_title, m_old;
	char m_value[12] { };
	usize m_length { }, m_position { };
	int m_row { }, m_column { };
	FallingCharacter m_falling[8] { };
	usize m_next_falling { }, m_typed_position { };
	float m_cursor_position { }, m_typed_at { };
	bool m_typed_active { };
	bool m_active { }, m_accepted { }, m_shift { }, m_filename { };
};

}

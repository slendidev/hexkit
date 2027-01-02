export module HexKit:Screen;

import CommonLib;
import smath;

import :AppData;
import :Config;
import :Font;
import :InputManager;
import :Renderer;

export namespace HexKit {

struct ScreenPalette {
	CL::Color<> foreground, muted, accent, secondary, background,
	    play_indicator;

	explicit ScreenPalette(ConfigStore const &config)
	    : foreground { config.get_color(InterfaceConfig::foreground).unwrap() }
	    , muted { config.get_color(InterfaceConfig::muted_foreground).unwrap() }
	    , accent { config.get_color(InterfaceConfig::primary_accent).unwrap() }
	    , secondary { config.get_color(InterfaceConfig::secondary_accent)
		        .unwrap() }
	    , background { config.get_color(InterfaceConfig::background).unwrap() }
	    , play_indicator {
		    config.get_color(InterfaceConfig::play_indicator).unwrap()
	    }
	{
	}
};

struct CursorAnimation {
	smath::Vec2 position { };
	smath::Vec2 target { };
	smath::Vec2 size { };
	smath::Vec2 selection_min { }, selection_max { };
	float moved_at { };
	bool positioned { };
	bool drawn_this_frame { };
	bool selection_visible { };
};

struct GridClipboard {
	struct Cell {
		u8 value { }, extra { }, kind { };
	};
	Cell cells[256][32] { };
	int rows { }, columns { };
};

struct ScreenContext {
	AppData &data;
	InputManager const &input;
	Renderer &renderer;
	Font const &font;
	ConfigStore &config;
	float t { };
	CursorAnimation &cursor_animation;
	GridClipboard &clipboard;
	ScreenPalette palette { config };

	void refresh_palette() { palette = ScreenPalette { config }; }

	auto cursor_animation_blend() const -> float
	{
		if (!config.get_bool(InterfaceConfig::cursor_animations).unwrap())
			return 1.f;
		return 1.f - CL::Math::exp(-20.f * renderer.dt());
	}

	void draw_cursor(smath::Vec2 pos, smath::Vec2 size) const
	{
		cursor_animation.drawn_this_frame = true;
		if (!cursor_animation.positioned) {
			cursor_animation.position = pos;
			cursor_animation.target = pos;
			cursor_animation.size = size;
			cursor_animation.moved_at = t;
			cursor_animation.positioned = true;
		} else if (cursor_animation.target.x() != pos.x()
		    || cursor_animation.target.y() != pos.y()) {
			cursor_animation.target = pos;
			cursor_animation.moved_at = t;
		}

		auto const blend { cursor_animation_blend() };
		cursor_animation.size.x()
		    += (size.x() - cursor_animation.size.x()) * blend;
		cursor_animation.size.y()
		    += (size.y() - cursor_animation.size.y()) * blend;
		cursor_animation.position.x()
		    += (cursor_animation.target.x() - cursor_animation.position.x())
		    * blend;
		cursor_animation.position.y()
		    += (cursor_animation.target.y() - cursor_animation.position.y())
		    * blend;
		if (CL::Math::abs(
		        cursor_animation.target.x() - cursor_animation.position.x())
		    < 0.01f)
			cursor_animation.position.x() = cursor_animation.target.x();
		if (CL::Math::abs(
		        cursor_animation.target.y() - cursor_animation.position.y())
		    < 0.01f)
			cursor_animation.position.y() = cursor_animation.target.y();
		// Round for drawing so the cursor reaches the final pixel before it
		// snaps.
		auto const nearest_pixel { [](float value) {
			return static_cast<float>(
			    static_cast<int>(value + (value < 0.f ? -0.5f : 0.5f)));
		} };
		pos = {
			nearest_pixel(cursor_animation.position.x()),
			nearest_pixel(cursor_animation.position.y()),
		};

		size = {
			nearest_pixel(cursor_animation.size.x()),
			nearest_pixel(cursor_animation.size.y()),
		};

		auto const fade_time {
			input.held(&InputState::enter) ? 0.f : t - cursor_animation.moved_at
		};
		auto const cursor_color {
			palette.accent.fade(0.75f + 0.25f * CL::Math::cos(fade_time * 3.f)),
		};
		float const left { pos.x() - 2 }, right { pos.x() + size.x() + 1 };
		float const top { pos.y() - 2 }, bottom { pos.y() + size.y() + 1 };

		for (int side { }; side < 2; ++side) {
			float const x { side == 0 ? left : right };
			float const inner { x + (side == 0 ? 2 : -2) };
			renderer.put_line(cursor_color, { x, top }, { inner, top });
			renderer.put_line(cursor_color, { x, top + 1 }, { x, top + 2 });
			renderer.put_line(cursor_color, { x, bottom }, { inner, bottom });
			renderer.put_line(
			    cursor_color, { x, bottom - 1 }, { x, bottom - 2 });
		}
	}
};

struct Screen {
	virtual ~Screen() = default;

	virtual void leave() noexcept { }
	virtual auto modal_active() const -> bool { return false; }

	virtual void tick(ScreenContext &) { }

	virtual auto playback_request(AppData const &data) const -> PlaybackRequest
	{
		return { .song_row = data.selected_song_row,
			.track = data.selected_song_track };
	}

	virtual auto selected_note(AppData const &) const -> CL::Option<u8>
	{
		return { };
	}

	virtual auto instrument_focus() -> InstrumentId * { return nullptr; }
	virtual auto is_instrument_editor() const -> bool { return false; }
	virtual auto pool_selection() const -> CL::Option<InstrumentId>
	{
		return { };
	}

	virtual auto name() const -> CL::StringView = 0;
	virtual auto identifier() const -> CL::Option<u8> { return { }; }
	virtual auto shorthand() const -> char = 0;
};
}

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
	float moved_at { };
	bool positioned { };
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

	void draw_cursor(smath::Vec2 pos, smath::Vec2 size) const
	{
		if (!cursor_animation.positioned
		    || cursor_animation.position.x() != pos.x()
		    || cursor_animation.position.y() != pos.y()) {
			cursor_animation.position = pos;
			cursor_animation.moved_at = t;
			cursor_animation.positioned = true;
		}

		auto const fade_time {
			input.held(&InputState::enter) ? 0.f : t - cursor_animation.moved_at
		};
		auto const cursor_color {
			palette.accent.fade(0.75f + 0.25f * CL::Math::cos(fade_time * 3.f)),
		};
		float const left { pos.x() - 3 }, right { pos.x() + size.x() };
		float const top { pos.y() - 3 }, bottom { pos.y() + size.y() };

		for (int side { }; side < 2; ++side) {
			float const x { side == 0 ? left : right };
			float const outer { x + side * 2 };
			renderer.put_line(cursor_color, { x, top }, { x + 2, top });
			renderer.put_line(
			    cursor_color, { outer, top + 1 }, { outer, top + 2 });
			renderer.put_line(
			    cursor_color, { x, bottom + 2 }, { x + 2, bottom + 2 });
			renderer.put_line(
			    cursor_color, { outer, bottom }, { outer, bottom + 1 });
		}
	}
};

struct Screen {
	virtual ~Screen() = default;

	virtual void leave() noexcept { }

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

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
	    , play_indicator { config.get_color(InterfaceConfig::play_indicator)
		        .unwrap() } { }
};

struct ScreenContext {
	AppData &data;
	InputManager const &input;
	Renderer &renderer;
	Font const &font;
	ConfigStore &config;
	float t { };
	ScreenPalette palette { config };
	CL::Color<> cursor_color { faded_accent() };

	auto faded_accent() const -> CL::Color<>
	{
		return palette.accent.fade(0.75f + 0.25f * CL::Math::cos(t * 3.f));
	}

	void refresh_palette()
	{
		palette = ScreenPalette { config };
		cursor_color = faded_accent();
	}

	void draw_cursor(smath::Vec2 pos, smath::Vec2 size) const
	{
		float const left { pos.x() - 3 }, right { pos.x() + size.x() };
		float const top { pos.y() - 3 }, bottom { pos.y() + size.y() };

		for (int side { }; side < 2; ++side) {
			float const x { side == 0 ? left : right };
			float const outer { x + side * 2 };
			renderer.put_line(cursor_color, { x, top }, { x + 2, top });
			renderer.put_line(cursor_color, { outer, top + 1 }, { outer, top + 2 });
			renderer.put_line(
			    cursor_color, { x, bottom + 2 }, { x + 2, bottom + 2 });
			renderer.put_line(cursor_color, { outer, bottom }, { outer, bottom + 1 });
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

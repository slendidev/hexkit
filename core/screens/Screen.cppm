export module HexKit:Screen;

import CommonLib;

import :AppData;
import :Config;
import :Font;
import :InputManager;
import :Renderer;

export namespace HexKit {

struct ScreenContext {
	AppData &data;
	InputManager const &input;
	Renderer &renderer;
	Font const &font;
	ConfigStore &config;
};

struct Screen {
	virtual ~Screen() = default;

	virtual void leave() noexcept { }
	virtual void tick(ScreenContext &) { }
	virtual auto selected_note(AppData const &) const -> CL::Option<u8>
	{
		return { };
	}

	virtual auto name() const -> CL::StringView = 0;
	virtual auto identifier() const -> CL::Option<u8> { return { }; }
	virtual auto shorthand() const -> char = 0;
};

}

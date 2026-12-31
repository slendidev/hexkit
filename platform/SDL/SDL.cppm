module;

#include <SDL3/SDL.h>

export module HexKit.SDL;

import CommonLib;
import HexKit;

namespace HexKit {

namespace {

struct SDLBackend final : Backend {
	bool init() noexcept override
	{
		if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO)) {
			SDL_Log("SDL_Init: %s", SDL_GetError());

			return false;
		}

		if (!SDL_CreateWindowAndRenderer("hexkit", SCREEN_W * m_scale,
		        SCREEN_H * m_scale, SDL_WINDOW_RESIZABLE, &m_window,
		        &m_renderer)) {
			SDL_Log("Window creation: %s", SDL_GetError());
			SDL_Quit();

			return false;
		}

		SDL_SetRenderVSync(m_renderer, 1);

		m_main_tex = SDL_CreateTexture(m_renderer, SDL_PIXELFORMAT_RGBA8888,
		    SDL_TEXTUREACCESS_STREAMING, SCREEN_W, SCREEN_H);
		if (!m_main_tex) {
			SDL_Log("Texture creation: %s", SDL_GetError());

			return false;
		}

		if (!SDL_SetTextureScaleMode(m_main_tex, SDL_SCALEMODE_NEAREST)) {
			SDL_Log("Texture scale mode: %s", SDL_GetError());

			return false;
		}

		SDL_SetTextureBlendMode(m_main_tex, SDL_BLENDMODE_NONE);

		SDL_AudioSpec spec { SDL_AUDIO_F32, 2, 48000 };
		m_audio = SDL_OpenAudioDeviceStream(
		    SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, nullptr, nullptr);
		if (!m_audio) {
			SDL_Log("Audio initialization: %s", SDL_GetError());

			return false;
		}

		// OpenAudioDeviceStream starts paused. Prime the queue before starting
		// the device so the first callback cannot underrun.
		for (int i { 0 }; i < 4; ++i) {
			if (!SDL_PutAudioStreamData(
			        m_audio, m_audio_buffer, sizeof(m_audio_buffer))) {
				SDL_Log("Audio priming: %s", SDL_GetError());
				return false;
			}
		}

		if (!SDL_ResumeAudioStreamDevice(m_audio)) {
			SDL_Log("Audio resume: %s", SDL_GetError());
			return false;
		}

		auto const device { SDL_GetAudioStreamDevice(m_audio) };
		auto const *name { SDL_GetAudioDeviceName(device) };
		SDL_Log("Audio playback: driver=%s, device=%s",
		    SDL_GetCurrentAudioDriver(), name ? name : "unknown");

		return true;
	}

	auto user_data_directory() const -> CL::Path override
	{
		auto *path { SDL_GetPrefPath("HexKit", "HexKit") };
		if (!path)
			return { };
		CL::Path result { CL::PathView(path) };
		SDL_free(path);
		return result;
	}

	void uninit() noexcept override
	{
		SDL_DestroyAudioStream(m_audio);
		SDL_DestroyRenderer(m_renderer);
		SDL_DestroyWindow(m_window);
		SDL_Quit();
	}

	void poll_events() noexcept override
	{
		m_should_close = false;

		SDL_Event event;

		while (SDL_PollEvent(&event)) {
			if (event.type == SDL_EVENT_QUIT)
				m_should_close = true;
			else if (event.type == SDL_EVENT_KEY_DOWN
			    || event.type == SDL_EVENT_KEY_UP) {
				auto const prev { m_scale };

				switch (event.key.key) {
				case SDLK_W:
				case SDLK_UP:
					m_input_state.up = event.key.down;
					break;
				case SDLK_S:
				case SDLK_DOWN:
					m_input_state.down = event.key.down;
					break;
				case SDLK_A:
				case SDLK_LEFT:
					m_input_state.left = event.key.down;
					break;
				case SDLK_D:
				case SDLK_RIGHT:
					m_input_state.right = event.key.down;
					break;
				case SDLK_SPACE:
				case SDLK_C:
					m_input_state.play = event.key.down;
					break;
				case SDLK_RETURN:
				case SDLK_V:
					m_input_state.enter = event.key.down;
					break;
				case SDLK_Z:
				case SDLK_LSHIFT:
				case SDLK_RSHIFT:
					m_input_state.mod = event.key.down;
					break;
				case SDLK_X:
				case SDLK_LCTRL:
				case SDLK_RCTRL:
				case SDLK_LALT:
				case SDLK_RALT:
					m_input_state.alt = event.key.down;
					break;
				case SDLK_F11:
				case SDLK_F:
					if (!event.key.down) {
						auto const flags { SDL_GetWindowFlags(m_window) };
						if (flags & SDL_WINDOW_FULLSCREEN)
							SDL_SetWindowFullscreen(m_window, false);
						else
							SDL_SetWindowFullscreen(m_window, true);
					}

					break;
				case SDLK_MINUS:
					if (!event.key.down) {
						m_scale--;
						if (m_scale == 0)
							m_scale = 4;
					}

					break;
				case SDLK_EQUALS:
					if (!event.key.down) {
						m_scale++;
						if (m_scale == 5)
							m_scale = 1;
					}

					break;
				}

				if (m_scale != prev)
					SDL_SetWindowSize(
					    m_window, SCREEN_W * m_scale, SCREEN_H * m_scale);
			}

			if (event.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN
			    || event.type == SDL_EVENT_GAMEPAD_BUTTON_UP) {
				switch (event.gbutton.button) {
				case SDL_GAMEPAD_BUTTON_DPAD_DOWN:
					m_input_state.down = event.gbutton.down;
					break;
				case SDL_GAMEPAD_BUTTON_DPAD_UP:
					m_input_state.up = event.gbutton.down;
					break;
				case SDL_GAMEPAD_BUTTON_DPAD_LEFT:
					m_input_state.left = event.gbutton.down;
					break;
				case SDL_GAMEPAD_BUTTON_DPAD_RIGHT:
					m_input_state.right = event.gbutton.down;
					break;
				case SDL_GAMEPAD_BUTTON_SOUTH:
					m_input_state.enter = event.gbutton.down;
					break;
				case SDL_GAMEPAD_BUTTON_EAST:
					m_input_state.play = event.gbutton.down;
					break;
				case SDL_GAMEPAD_BUTTON_WEST:
				case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER:
					m_input_state.mod = event.gbutton.down;
					break;
				case SDL_GAMEPAD_BUTTON_NORTH:
				case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER:
					m_input_state.alt = event.gbutton.down;
					break;
				}
			}
		}
	}

	[[nodiscard]]
	virtual bool should_close() const noexcept override
	{
		return m_should_close;
	}

	[[nodiscard]]
	virtual InputState const &input() const noexcept override
	{
		return m_input_state;
	}

	virtual void present(u8 *frame_data) noexcept override
	{
		if (!SDL_UpdateTexture(m_main_tex, nullptr, frame_data, 4 * SCREEN_W)) {
			SDL_Log("Texture update: %s", SDL_GetError());
			return;
		}

		int w, h;
		SDL_GetCurrentRenderOutputSize(m_renderer, &w, &h);

		float const scale_x { (float)w / SCREEN_W };
		float const scale_y { (float)h / SCREEN_H };
		float const scale { scale_x < scale_y ? scale_x : scale_y };

		SDL_FRect const src {
			.x = 0,
			.y = 0,
			.w = SCREEN_W,
			.h = SCREEN_H,
		};

		SDL_FRect const dst {
			.x = (w - SCREEN_W * scale) * 0.5f,
			.y = (h - SCREEN_H * scale) * 0.5f,
			.w = SCREEN_W * scale,
			.h = SCREEN_H * scale,
		};

		SDL_SetRenderDrawColor(m_renderer, 0, 0, 0, 255);
		SDL_RenderClear(m_renderer);
		SDL_RenderTexture(m_renderer, m_main_tex, &src, &dst);
		SDL_RenderPresent(m_renderer);
	}

	[[nodiscard]]
	virtual AudioBufferView acquire_audio_buffer() noexcept override
	{
		if (!m_audio)
			return { };

		int const queued { SDL_GetAudioStreamQueued(m_audio) };
		if (queued < 0) {
			SDL_Log("Audio queue: %s", SDL_GetError());

			return { };
		}

		if (queued >= 4096 * 2 * int(sizeof(float)))
			return { };

		return { CL::Span<float>(m_audio_buffer, 1024 * 2), 48000, 2 };
	}

	virtual void submit_audio(usize frames) noexcept override
	{
		if (m_audio && frames <= 1024
		    && !SDL_PutAudioStreamData(
		        m_audio, m_audio_buffer, int(frames * 2 * sizeof(float))))
			SDL_Log("Audio submission: %s", SDL_GetError());
	}

	virtual void discard_queued_audio() noexcept override
	{
		if (m_audio && !SDL_ClearAudioStream(m_audio))
			SDL_Log("Audio queue clear: %s", SDL_GetError());
	}

private:
	bool m_should_close { };
	InputState m_input_state { };

	SDL_AudioStream *m_audio { nullptr };
	float m_audio_buffer[1024 * 2] { };

	SDL_Window *m_window { nullptr };
	SDL_Renderer *m_renderer { nullptr };
	SDL_Texture *m_main_tex { nullptr };

	int m_scale { 2 };
};

} // namespace

export void run_sdl() { Application { CL::Box<SDLBackend>() }.run(); }

} // namespace HexKit

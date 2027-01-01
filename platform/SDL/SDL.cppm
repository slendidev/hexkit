module;

#include <SDL3/SDL.h>
#ifdef __ANDROID__
#	include <jni.h>
#endif

export module HexKit.SDL;

import CommonLib;
import HexKit;

namespace HexKit {

namespace {

struct SDLBackend final : Backend {
	bool init() noexcept override
	{
#ifdef __ANDROID__
		SDL_SetHint(SDL_HINT_ORIENTATIONS, "Portrait");
#endif
		if (!SDL_Init(SDL_INIT_VIDEO)) {
			SDL_Log("SDL_Init: %s", SDL_GetError());

			return false;
		}

		if (!SDL_CreateWindowAndRenderer("hexkit",
#ifdef __ANDROID__
		        SCREEN_W, SCREEN_W * 2,
#else
		        SCREEN_W * m_scale, SCREEN_H * m_scale,
#endif
		        SDL_WINDOW_RESIZABLE, &m_window, &m_renderer)) {
			SDL_Log("Window creation: %s", SDL_GetError());
			SDL_Quit();

			return false;
		}

		SDL_SetRenderVSync(m_renderer, 1);
#ifdef __ANDROID__
		SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, "0");
#endif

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

		SDL_SetAtomicInt(&m_foreground, 1);
		if (!SDL_AddEventWatch(lifecycle_event, this))
			SDL_Log("Audio lifecycle watch: %s", SDL_GetError());

		open_audio();

		return true;
	}

	auto user_data_directory() const -> CL::Path override
	{
#ifdef __ANDROID__
		auto const *path { SDL_GetAndroidInternalStoragePath() };
		return path ? CL::Path(CL::PathView(path)) : CL::Path(".");
#else
		auto *path { SDL_GetPrefPath("HexKit", "HexKit") };
		if (!path)
			return { };
		CL::Path result { CL::PathView(path) };
		SDL_free(path);
		return result;
#endif
	}

#ifdef __ANDROID__
	auto file_manager_directory() const -> CL::Path override
	{
		auto *env = static_cast<JNIEnv *>(SDL_GetAndroidJNIEnv());
		auto activity = static_cast<jobject>(SDL_GetAndroidActivity());
		if (!env || !activity)
			return user_data_directory();
		auto cls = env->GetObjectClass(activity);
		auto method = env->GetMethodID(
		    cls, "fileManagerDirectory", "()Ljava/lang/String;");
		auto value = method
		    ? static_cast<jstring>(env->CallObjectMethod(activity, method))
		    : nullptr;
		if (env->ExceptionCheck()) {
			env->ExceptionClear();
			value = nullptr;
		}
		auto result = user_data_directory();
		if (value) {
			auto chars = env->GetStringUTFChars(value, nullptr);
			if (chars) {
				result = CL::Path(CL::PathView(chars));
				env->ReleaseStringUTFChars(value, chars);
			}
			env->DeleteLocalRef(value);
		}
		env->DeleteLocalRef(cls);
		env->DeleteLocalRef(activity);
		return result;
	}
#endif

	void uninit() noexcept override
	{
		SDL_RemoveEventWatch(lifecycle_event, this);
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
#ifdef __ANDROID__
			if (event.type == SDL_EVENT_FINGER_DOWN
			    || event.type == SDL_EVENT_FINGER_MOTION
			    || event.type == SDL_EVENT_FINGER_UP
			    || event.type == SDL_EVENT_FINGER_CANCELED) {
				touch(event.tfinger,
				    event.type == SDL_EVENT_FINGER_UP
				        || event.type == SDL_EVENT_FINGER_CANCELED);
				continue;
			}
			if (event.type == SDL_EVENT_WILL_ENTER_BACKGROUND
			    || event.type == SDL_EVENT_WINDOW_FOCUS_LOST) {
				for (auto &finger : m_fingers)
					finger.active = false;
				m_input_state = { };
			}
#endif
			if (event.type == SDL_EVENT_AUDIO_DEVICE_REMOVED
			    && !event.adevice.recording)
				request_audio_recovery();
			else if (event.type == SDL_EVENT_AUDIO_DEVICE_ADDED
			    && !event.adevice.recording && !m_audio)
				m_next_audio_retry = 0;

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
#ifdef __ANDROID__
		float const scale_y { (float)h * .5f / SCREEN_H };
#else
		float const scale_y { (float)h / SCREEN_H };
#endif
		float const scale { scale_x < scale_y ? scale_x : scale_y };

		SDL_FRect const src {
			.x = 0,
			.y = 0,
			.w = SCREEN_W,
			.h = SCREEN_H,
		};

		SDL_FRect const dst {
			.x = (w - SCREEN_W * scale) * 0.5f,
#ifdef __ANDROID__
			.y = (h * .5f - SCREEN_H * scale) * .5f,
#else
			.y = (h - SCREEN_H * scale) * 0.5f,
#endif
			.w = SCREEN_W * scale,
			.h = SCREEN_H * scale,
		};

		SDL_SetRenderDrawColor(m_renderer, 0, 0, 0, 255);
		SDL_RenderClear(m_renderer);
		SDL_RenderTexture(m_renderer, m_main_tex, &src, &dst);
#ifdef __ANDROID__
		draw_controls(w, h);
#endif
		SDL_RenderPresent(m_renderer);
	}

	[[nodiscard]]
	virtual AudioBufferView acquire_audio_buffer() noexcept override
	{
		if (!SDL_GetAtomicInt(&m_foreground))
			return { };

		if (SDL_SetAtomicInt(&m_audio_resume_requested, 0))
			request_audio_recovery();

		if (!m_audio) {
			if (SDL_GetTicks() >= m_next_audio_retry)
				open_audio();
			if (!m_audio)
				return { };
		}

		int const queued { SDL_GetAudioStreamQueued(m_audio) };
		if (queued < 0) {
			SDL_Log("Audio queue: %s", SDL_GetError());
			request_audio_recovery();
			return { };
		}

		if (queued >= 4096 * 2 * int(sizeof(float))) {
			auto const now { SDL_GetTicks() };
			if (!m_audio_full_since)
				m_audio_full_since = now;
			else if (now - m_audio_full_since >= 2000) {
				SDL_Log("Audio queue stalled; reopening playback device");
				request_audio_recovery();
			}
			return { };
		}

		m_audio_full_since = 0;
		return { CL::Span<float>(m_audio_buffer, 1024 * 2), 48000, 2 };
	}

	virtual void submit_audio(usize frames) noexcept override
	{
		if (m_audio && frames <= 1024
		    && !SDL_PutAudioStreamData(
		        m_audio, m_audio_buffer, int(frames * 2 * sizeof(float)))) {
			SDL_Log("Audio submission: %s", SDL_GetError());
			request_audio_recovery();
		}
	}

	virtual void discard_queued_audio() noexcept override
	{
		if (m_audio && !SDL_ClearAudioStream(m_audio)) {
			SDL_Log("Audio queue clear: %s", SDL_GetError());
			request_audio_recovery();
		}
	}

private:
	static auto SDLCALL lifecycle_event(void *userdata, SDL_Event *event)
	    -> bool
	{
		auto &backend { *static_cast<SDLBackend *>(userdata) };
		if (event->type == SDL_EVENT_WILL_ENTER_BACKGROUND)
			SDL_SetAtomicInt(&backend.m_foreground, 0);
		else if (event->type == SDL_EVENT_DID_ENTER_FOREGROUND) {
			SDL_SetAtomicInt(&backend.m_audio_resume_requested, 1);
			SDL_SetAtomicInt(&backend.m_foreground, 1);
		}
		return true;
	}

	void request_audio_recovery() noexcept
	{
		if (m_audio) {
			SDL_DestroyAudioStream(m_audio);
			m_audio = nullptr;
		}
		m_audio_full_since = 0;
		m_next_audio_retry = SDL_GetTicks() + 1000;
	}

	void open_audio() noexcept
	{
		m_next_audio_retry = SDL_GetTicks() + 2000;
		if (!SDL_WasInit(SDL_INIT_AUDIO)
		    && !SDL_InitSubSystem(SDL_INIT_AUDIO)) {
			SDL_Log("Audio subsystem initialization: %s", SDL_GetError());
			return;
		}

		SDL_AudioSpec const spec { SDL_AUDIO_F32, 2, 48000 };
		m_audio = SDL_OpenAudioDeviceStream(
		    SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, nullptr, nullptr);
		if (!m_audio) {
			SDL_Log("Audio initialization: %s", SDL_GetError());
			return;
		}

		// The stream starts paused; queue silence before the first callback.
		float const silence[1024 * 2] { };
		for (int i { }; i < 4; ++i) {
			if (!SDL_PutAudioStreamData(m_audio, silence, sizeof(silence))) {
				SDL_Log("Audio priming: %s", SDL_GetError());
				SDL_DestroyAudioStream(m_audio);
				m_audio = nullptr;
				return;
			}
		}

		if (!SDL_ResumeAudioStreamDevice(m_audio)) {
			SDL_Log("Audio resume: %s", SDL_GetError());
			SDL_DestroyAudioStream(m_audio);
			m_audio = nullptr;
			return;
		}

		m_audio_full_since = 0;
		auto const device { SDL_GetAudioStreamDevice(m_audio) };
		auto const *name { SDL_GetAudioDeviceName(device) };
		SDL_Log("Audio playback: driver=%s, device=%s",
		    SDL_GetCurrentAudioDriver(), name ? name : "unknown");
	}

#ifdef __ANDROID__
	struct Control {
		int col, row;
		char const *label;
		bool InputState::*member;
	};

	static constexpr Control controls[] {
		{ 1, 0, "U", &InputState::up },
		{ 2, 0, "A", &InputState::alt },
		{ 3, 0, "E", &InputState::enter },
		{ 0, 1, "L", &InputState::left },
		{ 1, 1, "D", &InputState::down },
		{ 2, 1, "R", &InputState::right },
		{ 1, 2, "M", &InputState::mod },
		{ 2, 2, "P", &InputState::play },
	};

	struct Finger {
		SDL_TouchID device;
		SDL_FingerID id;
		int button;
		bool active;
	};

	Finger m_fingers[16] { };

	static SDL_FRect control_rect(Control const &c, int w, int h)
	{
		float cell = w / 4.6f;
		if (cell > h / 7.f)
			cell = h / 7.f;
		float left = (w - cell * 4.f) / 2.f;
		float top = h * .75f - cell * 1.5f;
		return { left + c.col * cell + cell * .06f,
			top + c.row * cell + cell * .06f, cell * .88f, cell * .88f };
	}

	void touch(SDL_TouchFingerEvent const &event, bool released)
	{
		int w = 0, h = 0;
		SDL_GetCurrentRenderOutputSize(m_renderer, &w, &h);
		int button = -1;
		for (int i = 0; i < 8; ++i) {
			auto r = control_rect(controls[i], w, h);
			SDL_FPoint point { event.x * w, event.y * h };
			if (SDL_PointInRectFloat(&point, &r))
				button = i;
		}

		Finger *slot = nullptr;
		for (auto &f : m_fingers)
			if (f.active && f.device == event.touchID
			    && f.id == event.fingerID) {
				slot = &f;
				break;
			}

		if (!slot && !released)
			for (auto &f : m_fingers)
				if (!f.active) {
					slot = &f;
					break;
				}
		if (slot)
			*slot = { event.touchID, event.fingerID, button, !released };
		for (auto const &c : controls)
			m_input_state.*c.member = false;
		for (auto const &f : m_fingers)
			if (f.active && f.button >= 0)
				m_input_state.*controls[f.button].member = true;
	}

	void draw_controls(int w, int h)
	{
		for (auto const &c : controls) {
			auto r = control_rect(c, w, h);
			bool held = m_input_state.*c.member;

			SDL_SetRenderDrawColor(
			    m_renderer, held ? 64 : 0, held ? 64 : 0, held ? 64 : 0, 255);
			SDL_RenderFillRect(m_renderer, &r);
			SDL_SetRenderDrawColor(m_renderer, 160, 160, 160, 255);
			SDL_RenderRect(m_renderer, &r);
			SDL_SetRenderDrawColor(m_renderer, 160, 160, 160, 255);

			auto line = [&](float x1, float y1, float x2, float y2) {
				SDL_RenderLine(m_renderer, r.x + x1 * r.w, r.y + y1 * r.h,
				    r.x + x2 * r.w, r.y + y2 * r.h);
			};
			auto arrow = [&](float dx, float dy) {
				line(.5f - dx, .5f - dy, .5f + dx, .5f + dy);
				line(.5f + dx, .5f + dy, .5f - dy * .65f, .5f + dx * .65f);
				line(.5f + dx, .5f + dy, .5f + dy * .65f, .5f - dx * .65f);
			};

			switch (c.label[0]) {
			case 'U':
				arrow(0, -.26f);
				break;
			case 'D':
				arrow(0, .26f);
				break;
			case 'L':
				arrow(-.26f, 0);
				break;
			case 'R':
				arrow(.26f, 0);
				break;
			case 'A': // Option symbol
				line(.24f, .30f, .40f, .30f);
				line(.40f, .30f, .60f, .70f);
				line(.60f, .70f, .76f, .70f);
				line(.58f, .30f, .76f, .30f);
				break;
			case 'E': // Return arrow
				line(.74f, .25f, .74f, .60f);
				line(.74f, .60f, .26f, .60f);
				line(.26f, .60f, .43f, .43f);
				line(.26f, .60f, .43f, .77f);
				break;
			case 'M': // Shift modifier
				line(.50f, .23f, .23f, .50f);
				line(.23f, .50f, .40f, .50f);
				line(.40f, .50f, .40f, .76f);
				line(.40f, .76f, .60f, .76f);
				line(.60f, .76f, .60f, .50f);
				line(.60f, .50f, .77f, .50f);
				line(.77f, .50f, .50f, .23f);
				break;
			case 'P':
				line(.34f, .24f, .76f, .50f);
				line(.76f, .50f, .34f, .76f);
				line(.34f, .76f, .34f, .24f);
				break;
			}
		}
	}
#endif

	bool m_should_close { };
	InputState m_input_state { };

	SDL_AtomicInt m_foreground { }, m_audio_resume_requested { };
	SDL_AudioStream *m_audio { nullptr };
	Uint64 m_audio_full_since { }, m_next_audio_retry { };
	float m_audio_buffer[1024 * 2] { };

	SDL_Window *m_window { nullptr };
	SDL_Renderer *m_renderer { nullptr };
	SDL_Texture *m_main_tex { nullptr };

	int m_scale { 2 };
};

} // namespace

export void run_sdl()
{
	// SDL's Android worker thread has a much smaller stack than desktop main.
	CL::Box<Application> app { CL::Box<SDLBackend>() };
	app->run();
}

} // namespace HexKit

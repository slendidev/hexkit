export module HexKit:Backend;

import CommonLib;

export namespace HexKit {

inline constexpr int SCREEN_W { 363 };
inline constexpr int SCREEN_H { 272 };

struct InputState {
	bool up { }, down { }, left { }, right { };
	bool alt { }, enter { }, mod { }, play { };
};

struct AudioBufferView {
	CL::Span<float> samples; // Interleaved PCM.
	u32 sample_rate;
	u32 channels;
};

struct Backend {
	Backend() = default;
	virtual ~Backend() = default;

	Backend(Backend const &) = delete;
	Backend(Backend &&) = delete;

	Backend &operator=(Backend const &) = delete;
	Backend &operator=(Backend &&) = delete;

	virtual bool init() noexcept = 0;
	virtual void uninit() noexcept = 0;
	virtual auto user_data_directory() const -> CL::Path = 0;
	virtual auto file_manager_directory() const -> CL::Path
	{
		return CL::Path(".");
	}

	virtual void poll_events() noexcept = 0;
	/// Backend requested application to stop.
	[[nodiscard]]
	virtual bool should_close() const noexcept = 0;
	/// Fetch input state. Must be called after `poll_events`!
	[[nodiscard]]
	virtual InputState const &input() const noexcept = 0;

	/// @brief Present a frame to be rendered.
	/// @param frame_data RGBA8 framebuffer.
	virtual void present(u8 *frame_data) noexcept = 0;

	[[nodiscard]]
	virtual AudioBufferView acquire_audio_buffer() noexcept = 0;
	virtual void submit_audio(usize frames) noexcept = 0;
	virtual void discard_queued_audio() noexcept = 0;
};

} // namespace HexKit

#pragma once

#include <cstddef>
#include <cstdint>
#include <span>

constexpr int SCREEN_W { 363 };
constexpr int SCREEN_H { 272 };

struct InputState {
	bool up { }, down { }, left { }, right { };
	bool a { }, b { }, start { }, select { };
};

struct AudioBufferView {
	std::span<float> samples; // Interleaved PCM.
	std::uint32_t sample_rate;
	std::uint32_t channels;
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

	virtual void poll_events() noexcept = 0;
	/// Backend requested application to stop.
	[[nodiscard]]
	virtual bool should_close() const noexcept = 0;
	/// Fetch input state. Must be called after `poll_events`!
	[[nodiscard]]
	virtual InputState const &input() const noexcept = 0;

	/// @brief Present a frame to be rendered.
	/// @param frame_data RGBA8 framebuffer.
	virtual void present(uint8_t *frame_data) noexcept = 0;

	[[nodiscard]]
	virtual AudioBufferView acquire_audio_buffer() noexcept = 0;
	virtual void submit_audio(std::size_t frames) noexcept = 0;
};

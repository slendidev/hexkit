export module HexKit:InputManager;

import CommonLib;

import :Backend;

export namespace HexKit {

enum class Direction { Up, Down, Left, Right };

struct InputManager {
	void update(InputState const &state, u64 time_ms) noexcept
	{
		m_navigation_moved = false;
		m_page_changed = false;
		m_previous = m_current;
		m_current = state;
		m_now_ms = time_ms;

		for (unsigned i { }; i < 4; ++i) {
			bool const down { m_current.*buttons[i] };
			m_repeat[i] = false;
			if (!down)
				continue;

			if (!(m_previous.*buttons[i])) {
				m_repeat[i] = true;
				m_next_repeat[i] = time_ms + 350;
			} else if (time_ms >= m_next_repeat[i]) {
				m_repeat[i] = true;
				m_next_repeat[i] = time_ms + 75;
			}
		}
	}

	auto held(bool InputState::*button) const noexcept -> bool
	{
		return m_current.*button;
	}

	auto pressed(bool InputState::*button) const noexcept -> bool
	{
		return m_current.*button && !(m_previous.*button);
	}

	auto released(bool InputState::*button) const noexcept -> bool
	{
		return !(m_current.*button) && m_previous.*button;
	}

	auto repeated(bool InputState::*button) const noexcept -> bool
	{
		for (unsigned i { }; i < 4; ++i)
			if (buttons[i] == button)
				return m_repeat[i];
		return pressed(button);
	}

	void mark_page_changed() const noexcept { m_page_changed = true; }
	auto page_changed() const noexcept -> bool { return m_page_changed; }

	void mark_navigation_moved() const noexcept { m_navigation_moved = true; }
	auto navigation_moved() const noexcept -> bool
	{
		return m_navigation_moved;
	}

	[[nodiscard]] auto time_ms() const noexcept -> u64 { return m_now_ms; }

private:
	static constexpr bool InputState::*buttons[] { &InputState::up,
		&InputState::down, &InputState::left, &InputState::right };
	mutable bool m_navigation_moved { };
	mutable bool m_page_changed { };
	bool m_repeat[4] { };
	u64 m_next_repeat[4] { };
	u64 m_now_ms { };
	InputState m_previous { };
	InputState m_current { };
};
}

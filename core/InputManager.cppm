module;

#include <chrono>

export module HexKit:InputManager;

import :Backend;

export namespace HexKit {

enum class Direction { Up, Down, Left, Right };

struct InputManager {
	void update(InputState const &state) noexcept
	{
		m_previous = m_current;
		m_current = state;
		auto const now { std::chrono::steady_clock::now() };
		for (unsigned i { }; i < 4; ++i) {
			bool const down { m_current.*buttons[i] };
			m_repeat[i] = false;
			if (!down)
				continue;
			if (!(m_previous.*buttons[i])) {
				m_repeat[i] = true;
				m_next_repeat[i] = now + std::chrono::milliseconds(350);
			} else if (now >= m_next_repeat[i]) {
				m_repeat[i] = true;
				m_next_repeat[i] = now + std::chrono::milliseconds(75);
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

	auto repeated(bool InputState::*button) const noexcept -> bool
	{
		for (unsigned i { }; i < 4; ++i)
			if (buttons[i] == button)
				return m_repeat[i];
		return pressed(button);
	}

private:
	static constexpr bool InputState::*buttons[] { &InputState::up,
		&InputState::down, &InputState::left, &InputState::right };
	bool m_repeat[4] { };
	std::chrono::steady_clock::time_point m_next_repeat[4] { };
	InputState m_previous { };
	InputState m_current { };
};

}

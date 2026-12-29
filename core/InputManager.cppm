export module HexKit:InputManager;

import :Backend;

export namespace HexKit {

enum class Direction { Up, Down, Left, Right };

struct InputManager {
	void update(InputState const &state) noexcept
	{
		m_previous = m_current;
		m_current = state;
	}

	auto held(bool InputState::*button) const noexcept -> bool
	{
		return m_current.*button;
	}

	auto pressed(bool InputState::*button) const noexcept -> bool
	{
		return m_current.*button && !(m_previous.*button);
	}

private:
	InputState m_previous {};
	InputState m_current {};
};

}

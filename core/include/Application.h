#pragma once

#include "Backend.h"

#include <memory>
#include <utility>

/// Main application state.
struct Application {
	Application(std::unique_ptr<Backend> backend)
	    : m_backend { std::move(backend) }
	{
	}

	Application(Application const &) = delete;
	Application(Application &&) = delete;

	Application &operator=(Application const &) = delete;
	Application &operator=(Application &&) = delete;

	void run() noexcept;

private:
	bool m_running { true };
	std::unique_ptr<Backend> m_backend;
};

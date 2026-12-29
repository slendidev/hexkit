export module HexKit:Application;

import CommonLib;
import :Backend;

export namespace HexKit {

/// Main application state.
struct Application {
	Application(CL::Box<Backend> backend)
	    : m_backend { CL::move(backend) }
	{
	}

	Application(Application const &) = delete;
	Application(Application &&) = delete;

	Application &operator=(Application const &) = delete;
	Application &operator=(Application &&) = delete;

	void run() noexcept;

private:
	bool m_running { true };
	CL::Box<Backend> m_backend;
};

} // namespace HexKit

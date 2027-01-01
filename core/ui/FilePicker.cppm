export module HexKit:FilePicker;

import CommonLib;
import smath;
import :Backend;
import :Config;
import :InputManager;
import :Renderer;
import :Screen;

export namespace HexKit {

class FilePicker {
	struct Entry {
		CL::String name;
		CL::Path path;
		bool directory { };
	};

public:
	void open(CL::StringView title = "Select file",
	    CL::StringView extension = { }, CL::PathView initial_directory = ".",
	    bool choose_directory = false)
	{
		m_choose_directory = choose_directory;
		m_title = CL::String(title);
		m_extension = CL::String(extension);
		m_active = true;
		m_accepted = false;
		m_preview_requested = false;
		m_preview_held = false;
		m_directory = CL::Path(initial_directory);
		refresh();
	}

	auto active() const -> bool { return m_active; }

	auto preview_held() const -> bool { return m_active && m_preview_held; }

	auto accepted() const -> bool { return m_accepted; }

	auto directory() const -> CL::PathView { return m_directory.view(); }

	auto selected_path() const -> CL::PathView
	{
		return m_selected_path.view();
	}

	auto take_preview_request() -> CL::Path
	{
		if (!m_preview_requested)
			return { };

		m_preview_requested = false;

		return m_preview_path;
	}

	void tick(ScreenContext &ctx)
	{
		auto const &input { ctx.input };
		auto const previous_selection { m_selected };
		if (!input.held(&InputState::play))
			m_preview_held = false;
		if (input.pressed(&InputState::alt)) {
			m_active = false;
			return;
		}

		if (input.repeated(&InputState::up) && m_selected > 0)
			--m_selected;
		if (input.repeated(&InputState::down)
		    && m_selected + 1 < m_entries.size())
			++m_selected;
		if (input.pressed(&InputState::left)) {
			auto components { m_directory.components() };
			auto const last { components.next_back() };
			if (last && last->kind == CL::PathComponentKind::CurrentDirectory)
				m_directory = CL::Path("..");
			else if (last
			    && last->kind == CL::PathComponentKind::ParentDirectory)
				m_directory.push(CL::PathView(".."));
			else if (m_directory.pop() && m_directory.is_empty())
				m_directory = CL::Path(".");
			refresh();
		} else if (!m_entries.is_empty()) {
			auto const &entry { m_entries[m_selected] };

			if (input.pressed(&InputState::right)
			    || input.pressed(&InputState::enter)) {
				if (m_choose_directory && entry.directory
				    && input.pressed(&InputState::enter)) {
					m_selected_path = entry.path;
					m_accepted = true;
					m_active = false;
				} else if (entry.directory) {
					m_directory = entry.path;
					refresh();
				} else if (input.pressed(&InputState::enter)
				    && matches_extension(entry.path.view())) {
					m_selected_path = CL::Path(entry.path.view());
					m_accepted = true;
					m_active = false;
				}
			}
		}

		if (m_selected != previous_selection) {
			input.mark_navigation_moved();
			m_preview_held = false;
		}
		if (m_active && input.held(&InputState::play) && !m_preview_held
		    && !m_entries.is_empty()) {
			auto const &entry { m_entries[m_selected] };
			if (!entry.directory && is_wav(entry.path.view())) {
				m_preview_path = CL::Path(entry.path.view());
				m_preview_requested = true;
				m_preview_held = true;
			}
		}

		constexpr usize visible_rows { 18 };
		if (m_selected < m_scroll)
			m_scroll = m_selected;
		if (m_selected >= m_scroll + visible_rows)
			m_scroll = m_selected - visible_rows + 1;
		auto const fg {
			ctx.config.get_color(InterfaceConfig::foreground).unwrap()
		};
		auto const muted {
			ctx.config.get_color(InterfaceConfig::muted_foreground).unwrap(),
		};
		auto const accent {
			ctx.config.get_color(InterfaceConfig::primary_accent).unwrap(),
		};
		ctx.renderer.draw_string(fg, ctx.font, m_title.view(), { 16, 16 });
		ctx.renderer.draw_string(
		    muted, ctx.font, m_directory.as_string(), { 16, 28 });

		for (usize i { m_scroll };
		    i < m_entries.size() && i < m_scroll + visible_rows; ++i) {
			auto const &entry { m_entries[i] };
			auto const text {
				entry.directory ? CL::format("{}/", entry.name) : entry.name,
			};
			auto view { text.view() };
			if (view.size() > 40)
				view = view.substring(0, 40);
			ctx.renderer.draw_string(i == m_selected ? accent : fg, ctx.font,
			    view, { 16, 44.f + 12.f * float(i - m_scroll) });
		}
	}

private:
	auto matches_extension(CL::PathView path) const -> bool
	{
		if (m_extension.is_empty())
			return true;

		auto const extension { path.file_extension() };
		if (!extension)
			return false;

		auto expected { m_extension.view() };
		if (expected.size() && expected.data()[0] == '.')
			expected = expected.substring(1);
		return extension->equals_ignore_case(expected);
	}

	static auto is_wav(CL::PathView path) -> bool
	{
		auto const extension { path.file_extension() };

		return extension
		    && extension->equals_ignore_case(CL::StringView("wav"));
	}

	void refresh()
	{
		m_preview_held = false;
		m_entries.clear();
		m_selected = m_scroll = 0;
		auto directory { CL::fs::read_dir(m_directory.view()) };
		if (directory.is_err())
			return;

		while (auto next { directory->next() }) {
			if (next->is_err())
				break;

			auto item { CL::move(next->unwrap()) };
			bool const is_directory {
				CL::fs::read_dir(item.path.view()).is_ok()
			};
			if ((!is_directory && m_choose_directory)
			    || (!is_directory && !matches_extension(item.path.view())))
				continue;

			m_entries.push(Entry { CL::String(item.file_name()),
			    CL::move(item.path), is_directory });
		}

		if (m_choose_directory) {
			m_entries.push(Entry { CL::String("."), m_directory, true });
		}

		// Directories first, then names, with no transient allocations.
		for (usize i { 1 }; i < m_entries.size(); ++i) {
			usize j { i };

			while (j > 0
			    && ((m_entries[j].directory && !m_entries[j - 1].directory)
			        || (m_entries[j].directory == m_entries[j - 1].directory
			            && m_entries[j].name < m_entries[j - 1].name))) {
				CL::swap(m_entries[j], m_entries[j - 1]);
				--j;
			}
		}
	}

	bool m_choose_directory { };
	bool m_active { }, m_accepted { }, m_preview_requested { },
	    m_preview_held { };
	usize m_selected { }, m_scroll { };
	CL::Path m_directory;
	CL::Path m_selected_path, m_preview_path;
	CL::String m_title, m_extension;
	CL::ArrayList<Entry> m_entries;
};

} // namespace HexKit

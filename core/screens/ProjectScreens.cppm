export module HexKit:ProjectScreens;

import CommonLib;
import smath;

import :AppData;
import :Backend;
import :Config;
import :Font;
import :InputManager;
import :Instruments;
import :Renderer;
import :Screen;
import :Sample;
import :Grid;

namespace HexKit {
struct ConfigPage : Screen {
	struct Row {
		CL::String name, key;
		bool section;
	};

	CL::String path;
	int selected { }, component { }, scroll { };
	CL::TreeMap<CL::String, int> section_rows;
	ConfigField field;

	virtual auto rows(ScreenContext &ctx) -> CL::ArrayList<Row> = 0;
	virtual auto value(ScreenContext &ctx, CL::String const &key)
	    -> CL::Option<ConfigValue &> = 0;
	virtual auto root_path() const -> CL::String { return ""; }
	virtual void value_changed(ScreenContext &) { }

	void tick(ScreenContext &ctx) override
	{
		auto items { rows(ctx) };
		if (items.is_empty())
			return;

		if (selected >= static_cast<int>(items.size()))
			selected = static_cast<int>(items.size()) - 1;

		auto const &input { ctx.input };
		auto const previous_selected { selected };
		auto const previous_component { component };
		if (!input.held(&InputState::mod) && !input.held(&InputState::enter)) {
			if (input.repeated(&InputState::up) && selected > 0)
				--selected;
			if (input.repeated(&InputState::down)
			    && selected + 1 < static_cast<int>(items.size()))
				++selected;

			auto &row { items[selected] };
			auto setting {
				row.section ? CL::Option<ConfigValue &> { }
				            : value(ctx, row.key),
			};

			bool const color_row {
				setting && setting->value.get<CL::Color<>>(),
			};

			if (row.section && input.pressed(&InputState::right)) {
				input.mark_navigation_moved();
				section_rows.insert_or_replace(path, selected);
				path = row.key;
				auto const saved { section_rows.get(path) };
				selected = saved ? *saved : 0;
				scroll = 0;
				items = rows(ctx);
			} else if (input.pressed(&InputState::left)
			    && (!color_row || component == 0) && path != root_path()) {
				input.mark_navigation_moved();
				section_rows.insert_or_replace(path, selected);
				usize pos { path.size() };

				while (pos > 0 && path.data()[pos - 1] != '/')
					--pos;
				path = CL::String(
				    CL::StringView(path.data(), pos ? pos - 1 : 0));
				auto const saved { section_rows.get(path) };
				selected = saved ? *saved : 0;
				scroll = 0;
				items = rows(ctx);
			} else if (color_row) {
				if (input.pressed(&InputState::right) && component < 2)
					++component;
				if (input.pressed(&InputState::left) && component > 0)
					--component;
			}
		}

		if (selected != previous_selected || component != previous_component)
			input.mark_navigation_moved();

		if (items.is_empty())
			return;

		if (selected >= static_cast<int>(items.size()))
			selected = static_cast<int>(items.size()) - 1;

		auto &row { items[selected] };
		if (auto setting {
		        row.section ? CL::Option<ConfigValue &> { }
		                    : value(ctx, row.key),
		    };
		    setting) {
			if (field.update(input, *setting, component))
				value_changed(ctx);
			if (input.held(&InputState::enter))
				ctx.refresh_palette();
		}

		constexpr int visible { 17 };
		if (selected < scroll)
			scroll = selected;
		if (selected >= scroll + visible)
			scroll = selected - visible + 1;

		auto const fg { ctx.palette.foreground };

		auto const accent { ctx.palette.accent };

		for (int i { scroll };
		    i < static_cast<int>(items.size()) && i < scroll + visible; ++i) {
			auto const &item { items[i] };
			float const y { 40.f + 12.f * (i - scroll) };
			bool const active { i == selected };
			draw_text(ctx, CL::StringView(item.name.data(), item.name.size()),
			    { 16, y }, active ? accent : fg);

			if (item.section) {
				draw_text(ctx, "->", { 288, y }, active ? accent : fg);
				continue;
			}

			auto setting { value(ctx, item.key) };
			if (!setting)
				continue;

			field.draw(ctx, *setting, item.name.view(), y, active, component);
		}
	}
};

export struct SettingsScreen final : ConfigPage {
	SettingsScreen() { path = root_path(); }

	void value_changed(ScreenContext &ctx) override
	{
		ctx.config.changed = true;
	}

	auto root_path() const -> CL::String override { return "core"; }

	auto name() const -> CL::StringView override { return "Settings"; }

	auto shorthand() const -> char override { return 'F'; }

	auto rows(ScreenContext &ctx) -> CL::ArrayList<Row> override
	{
		CL::ArrayList<Row> result;

		for (int numbered { 0 }; numbered < 2; ++numbered)
			for (auto const &[key, label] : ctx.config.get_labels().iter()) {
				auto const k { key.view() };
				if (k.size() <= path.size() + 1 || !k.starts_with(path.view())
				    || k.data()[path.size()] != '/')
					continue;
				auto const first { k.data()[path.size() + 1] };
				if ((first >= '0' && first <= '9') != (numbered == 1))
					continue;

				usize start { path.size() + 1 }, end { start };

				while (end < k.size() && k.data()[end] != '/')
					++end;

				if (end < k.size()) {
					CL::String section { k.substring(0, end) };
					bool found { false };

					for (auto const &r : result.iter())
						if (r.key == section)
							found = true;
					if (!found) {
						CL::String name { k.substring(start, end - start) };
						if (name.size() && name.data()[0] >= 'a'
						    && name.data()[0] <= 'z')
							name.data()[0] -= 'a' - 'A';
						result.push(
						    Row { CL::move(name), CL::move(section), true });
					}
				} else
					result.push(Row { label, key, false });
			}

		return result;
	}

	auto value(ScreenContext &ctx, CL::String const &key)
	    -> CL::Option<ConfigValue &> override
	{
		return ctx.config.get_value(key);
	}
};

export struct ProjectScreen final : Screen {
	Cursor cursor;
	ConfigField field;

	auto name() const -> CL::StringView override { return "Project"; }
	auto shorthand() const -> char override { return 'J'; }

	void tick(ScreenContext &ctx) override
	{
		auto &data { ctx.data };
		auto const &input { ctx.input };
		cursor.update(input, 11, 1);
		auto tempo { data.project.project_config.get_value("tempo") };
		if (data.text_keyboard_completed) {
			if (data.text_keyboard_accepted)
				data.project.project_name
				    = CL::FixedString<12>(data.text_keyboard_value.view());
			data.text_keyboard_completed = false;
		}
		char chars[12];
		for (usize i { }; i < 12; ++i)
			chars[i] = i < data.project.project_name.size()
			    ? data.project.project_name.data()[i]
			    : '-';

		if (cursor.row == 0 && input.pressed(&InputState::enter)
		    && !input.held(&InputState::mod)) {
			data.text_keyboard_title = "Project name";
			data.text_keyboard_initial
			    = CL::String(data.project.project_name.view());
			data.text_keyboard_filename = true;
			data.text_keyboard_requested = true;
		} else if (cursor.row == 1) {
			field.update(input, *tempo, 0);
		} else if (cursor.row == 2) {
			if (GridEditor::reset_pressed(input))
				data.project.transpose = 0;
			else if (input.held(&InputState::enter)) {
				int const delta {
					(input.repeated(&InputState::up) ? 1 : 0)
					    - (input.repeated(&InputState::down) ? 1 : 0)
					    + (input.repeated(&InputState::right) ? 12 : 0)
					    - (input.repeated(&InputState::left) ? 12 : 0),
				};
				data.project.transpose = static_cast<i8>(CL::Math::clamp(
				    int(data.project.transpose) + delta, -48, 48));
			}
		} else if (cursor.row >= 3 && cursor.row <= 5) {
			auto &project { data.project };
			if (cursor.row == 3) {
				if (input.pressed(&InputState::enter)
				    && !input.held(&InputState::mod))
					project.scale_lock = !project.scale_lock;
			} else if (input.held(&InputState::enter)) {
				auto &v { cursor.row == 4 ? project.scale_root
					                      : project.scale_type };
				int const low { 0 };
				int const high {
					cursor.row == 4 ? 11 : ProjectData::scale_count - 1
				};
				int const delta { int(input.repeated(&InputState::up))
					+ int(input.repeated(&InputState::right))
					- int(input.repeated(&InputState::down))
					- int(input.repeated(&InputState::left)) };
				if (GridEditor::reset_pressed(input))
					v = low;
				else
					v = static_cast<u8>(
					    CL::Math::clamp(int(v) + delta, low, high));
			}
		} else if (cursor.row == 6 && input.pressed(&InputState::enter)
		    && !input.held(&InputState::mod)) {
			data.project_action = AppData::ProjectAction::New;
			data.confirmation_question = "Discard current project?";
			data.project_message = "";
		} else if (cursor.row >= 7 && cursor.row <= 10
		    && input.pressed(&InputState::enter)
		    && !input.held(&InputState::mod)) {
			data.file_picker_extension = ".prj";
			if (cursor.row == 7) {
				data.project_action = AppData::ProjectAction::Load;
				data.file_picker_title = "Load project";
			} else if (cursor.row == 8) {
				data.project_action = AppData::ProjectAction::Save;
				data.file_picker_title = "Save project in";
			} else {
				data.project_action = cursor.row == 9
				    ? AppData::ProjectAction::Render
				    : AppData::ProjectAction::RenderStems;
				data.file_picker_title
				    = cursor.row == 9 ? "Render WAV in" : "Render WAV stems in";
				data.file_picker_extension = ".wav";
			}

			data.file_picker_initial_directory = data.file_manager_directory;
			data.file_picker_requested = true;
			data.project_message = "";
		}

		char const *labels[] {
			"Name",
			"Tempo",
			"Transpose",
			"Scale lock",
			"Root note",
			"Scale",
			"New project",
			"Load project",
			"Save project",
			"Render WAV",
			"Render WAV stems",
		};
		constexpr float rows[] { 40, 52, 64, 76, 88, 100, 124, 136, 148, 160,
			172 };

		for (int i { 0 }; i < 11; ++i)
			draw_text(ctx, labels[i], { 16, rows[i] },
			    cursor.row == i ? ctx.palette.accent : ctx.palette.foreground);
		for (int i { 0 }; i < 12; ++i) {
			smath::Vec2 pos { 208.f + 8.f * i, 40 };
			draw_text(ctx, CL::StringView(chars + i, 1), pos,
			    chars[i] == '-' ? ctx.palette.muted : ctx.palette.foreground);
		}
		if (cursor.row == 0)
			ctx.draw_cursor({ 208, 40 }, { 96, 8 });

		field.draw(ctx, *tempo, "Tempo", 52, cursor.row == 1, 0);
		auto const transpose {
			CL::format("{}{}", data.project.transpose > 0 ? "+" : "",
			    int(data.project.transpose)),
		};
		GridCell { ctx,
			{ 304.f - ctx.renderer.measure_string(transpose.view()).x(), 64 },
			cursor.row == 2 }
		    .text(transpose.view());
		if (cursor.row == 2)
			data.status_hint = CL::format(
			    "Transpose: {} semitones", int(data.project.transpose));
		auto &project { data.project };
		constexpr CL::StringView roots[] { "C", "C#", "D", "D#", "E", "F", "F#",
			"G", "G#", "A", "A#", "B" };
		auto draw_setting = [&](int row, CL::StringView value) {
			GridCell { ctx,
				{ 304.f - ctx.renderer.measure_string(value).x(), rows[row] },
				cursor.row == row }
			    .text(value);
		};
		draw_setting(3, project.scale_lock ? "ON" : "OFF");
		draw_setting(4, roots[project.scale_root]);
		draw_setting(5, ProjectData::scale_names[project.scale_type]);
		if (cursor.row >= 6)
			data.status_hint = data.project_message;
	}
};

export struct GrooveScreen final : Screen {
	Cursor cursor;
	int slot { };
	auto name() const -> CL::StringView override { return "Groove"; }
	auto identifier() const -> CL::Option<u8> override
	{
		return static_cast<u8>(slot);
	}
	auto shorthand() const -> char override { return 'G'; }

	void tick(ScreenContext &ctx) override
	{
		auto const &input { ctx.input };
		cursor.update(input, ProjectData::groove_steps + 1, 1);
		int const delta {
			int(input.repeated(&InputState::up))
			    - int(input.repeated(&InputState::down))
			    + 4
			        * (int(input.repeated(&InputState::right))
			            - int(input.repeated(&InputState::left))),
		};

		if (input.held(&InputState::enter) && cursor.row == 0)
			slot = CL::Math::clamp(
			    slot + delta, 0, ProjectData::groove_count - 1);

		auto &g { ctx.data.project.grooves[slot] };
		if (cursor.row >= 1) {
			int const i { cursor.row - 1 };
			if (GridEditor::reset_pressed(input)) {
				if (i == 0) {
					g.ticks[0] = 6;
					g.length = 1;
				} else if (i < g.length) {
					g.length = static_cast<u8>(i);
					for (int j { i }; j < ProjectData::groove_steps; ++j)
						g.ticks[j] = 6;
				}
			} else if (input.held(&InputState::enter) && delta) {
				g.ticks[i] = static_cast<u8>(
				    CL::Math::clamp(int(g.ticks[i]) + delta, 1, 24));
				if (i >= g.length)
					g.length = static_cast<u8>(i + 1);
			}
		}
		if (cursor.row == 0) {
			ctx.draw_cursor(
			    { 24.f + ctx.renderer.measure_string(name()).x(), 16.f },
			    ctx.renderer.measure_string("00"));
			ctx.data.status_hint = CL::format("Groove {:02X}", slot);
		}

		for (int i { }; i < ProjectData::groove_steps; ++i) {
			float const y { 32.f + 10.f * i };
			auto label { CL::format("{:X}", i) };
			draw_text(ctx, label.view(), { 16, y }, ctx.palette.muted);
			GridCell { ctx, { 40, y }, cursor.row == i + 1 }.byte(i < g.length
			        ? CL::Option<u8> { g.ticks[i] }
			        : CL::Option<u8> { });
		}

		if (cursor.row >= 1) {
			int const i { cursor.row - 1 };

			if (i < g.length)
				ctx.data.status_hint
				    = CL::format("Step {:X}: {} ticks", i, int(g.ticks[i]));
		}
	}
};

export struct MixerScreen final : Screen {
	auto name() const -> CL::StringView override { return "Mixer"; }
	auto shorthand() const -> char override { return 'M'; }
	Cursor cursor;
	GridEditor editor;
	using Channel = ProjectData::MixerChannel;
	static constexpr u8 Channel::*controls[] { &Channel::volume, &Channel::pan,
		&Channel::chorus, &Channel::delay, &Channel::reverb,
		&Channel::dj_filter };
	static constexpr CL::StringView labels[] {
		"VOL",
		"PAN",
		"CHO",
		"DEL",
		"REV",
		"DJF",
		"MUT",
		"SOL",
	};
	void tick(ScreenContext &ctx) override
	{
		auto &project { ctx.data.project };
		cursor.update(ctx.input, 10, ProjectData::tracks);
		auto &selected { project.mixer[cursor.column] };
		int const row { cursor.row };
		if (row < 6 || row >= 8) {
			auto &value {
				row == 8       ? project.master_volume
				    : row == 9 ? project.master_dj_filter
				               : selected.*controls[row],
			};

			editor.update(
			    ctx.input, cursor.column, CL::Option<u8> { value },
			    [&](u8 v) { value = v; },
			    [&] {
				    value = row == 8 ? 255
				        : row == 9   ? 128
				                     : Channel { }.*controls[row];
			    });

			ctx.data.status_hint = hint(row, value);
		} else {
			auto &flag { row == 6 ? selected.mute : selected.solo };
			editor.update_bool(ctx.input, flag, false);
			if (row == 6)
				ctx.data.status_hint = flag ? "Muted" : "Unmuted";
			else
				ctx.data.status_hint = flag ? "Solo" : "Solo off";
		}

		for (int r { }; r < 8; ++r)
			draw_text(ctx, labels[r], { 16, 124.f + r * 12.f },
			    ctx.palette.foreground);

		for (int col { }; col < ProjectData::tracks; ++col) {
			float const x { 48.f + 32.f * col };
			auto const &channel { project.mixer[col] };
			char const title { static_cast<char>('1' + col) };
			draw_text(ctx, CL::StringView(&title, 1), { x + 4, 40 },
			    ctx.palette.foreground);

			for (int side { }; side < 2; ++side) {
				float const height {
					64.f
					    * CL::Math::clamp(
					        ctx.data.channel_peaks[col][side], 0.f, 1.f),
				};
				ctx.renderer.draw_rectangle(ctx.palette.play_indicator,
				    { x + side * 8.f, 116.f - height }, { 7, height });
			}

			for (int r { }; r < 8; ++r) {
				bool const selected_cell { row == r && cursor.column == col };
				GridCell const cell { ctx, { x, 124.f + r * 12.f },
					selected_cell };
				if (r < 6)
					cell.byte(channel.*controls[r]);
				else {
					bool const enabled { r == 6 ? channel.mute : channel.solo };
					cell.text(enabled ? "ON" : "--", !enabled);
				}
			}
		}

		draw_text(ctx, "MASTER", { 16, 232 }, ctx.palette.foreground);
		GridCell { ctx, { 72, 232 }, row == 8 }.byte(project.master_volume);
		draw_text(ctx, "DJF", { 120, 232 }, ctx.palette.foreground);
		GridCell { ctx, { 152, 232 }, row == 9 }.byte(project.master_dj_filter);
	}

	static auto hint(int row, u8 value) -> CL::String
	{
		if (row == 1) {
			if (value == 128)
				return CL::String("Pan: Center");

			return CL::format("Pan: {}% {}",
			    CL::Math::abs(int(value) - 128) * 100
			        / (value < 128 ? 128 : 127),
			    value < 128 ? "left" : "right");
		}

		if (row == 5 || row == 9) {
			if (value == 128)
				return CL::String("DJ filter: Off");

			return CL::format("{}: {} Hz",
			    value < 128 ? "Low-pass" : "High-pass",
			    int(ProjectData::dj_cutoff(value)));
		}

		constexpr CL::StringView names[] {
			"Volume",
			"Pan",
			"Chorus",
			"Delay",
			"Reverb",
		};

		return CL::format("{}: {}%",
		    row == 8 ? CL::StringView("Master") : names[row],
		    value * 100 / 255);
	}
};
}

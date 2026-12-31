export module HexKit:InstrumentScreens;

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

constexpr Column table_columns[] {
	{ "TRANS", 48 },
	{ "VOL", 32 },
	{ "FX1", 24 },
	{ "", 24 },
	{ "FX2", 24 },
	{ "", 24 },
	{ "FX3", 24 },
	{ "", 24 },
};

export struct InstrumentScreen final : Screen {
	using EnterArg = InstrumentId;

	auto name() const -> CL::StringView override { return "Instrument"; }

	auto shorthand() const -> char override { return 'I'; }

	auto instrument_focus() -> InstrumentId * override { return &m_id; }
	auto is_instrument_editor() const -> bool override { return true; }
	auto identifier() const -> CL::Option<u8> override { return m_id.value; }

	void enter(InstrumentId id) { m_id = id; }

	auto selected_instrument(AppData const &) const -> CL::Option<InstrumentId>
	{
		return m_id;
	}

	void tick(ScreenContext &ctx) override
	{
		auto &instrument { ctx.data.project.instruments[m_id.value] };
		ctx.data.sidebar_hidden
		    = ctx.data.instrument_types[instrument.type].name.view()
		    == "MatrixFM";
		auto const &importer {
			ctx.data.instrument_types[instrument.type].importer
		};
		m_import_index = CL::Math::min(m_import_index, importer.max_index);
		bool import_result { };
		if (ctx.data.file_picker_completed) {
			if (ctx.data.file_picker_accepted) {
				if (importer.load) {
					import_result = true;
					if (importer.load(ctx.data.file_picker_path.view(),
					        m_import_index, instrument.parameters,
					        instrument.name))
						ctx.data.status_hint = CL::format(
						    "{} patch imported", importer.description);
					else
						ctx.data.status_hint = CL::format(
						    "{} import failed", importer.description);
				} else {
					SampleData sample;
					bool const sf2 {
						ctx.data.instrument_types[instrument.type].name.view()
						== "SF2Synth"
					};
					if (sf2 ? load_soundfont(
					              ctx.data.file_picker_path.view(), sample)
					        : load_wav(
					              ctx.data.file_picker_path.view(), sample)) {
						instrument.sample_path = ctx.data.file_picker_path;
						sample.generation = instrument.sample.generation + 1;
						instrument.sample = CL::move(sample);
					} else
						ctx.data.status_hint
						    = CL::String("Failed to load sample");
				}
			}
			ctx.data.file_picker_completed = false;
		}

		auto const &input { ctx.input };
		if (importer.load && m_row == 0 && !m_preset_button
		    && input.held(&InputState::enter)) {
			if (input.held(&InputState::mod)) {
				if (input.repeated(&InputState::up)
				    && m_import_index < importer.max_index)
					++m_import_index;
				if (input.repeated(&InputState::down) && m_import_index > 0)
					--m_import_index;
			} else if (GridEditor::reset_pressed(input)) {
				ctx.data.file_picker_title = CL::String(importer.title);
				ctx.data.file_picker_extension = CL::String(importer.extension);
				ctx.data.file_picker_initial_directory
				    = ctx.data.file_manager_directory;
				ctx.data.file_picker_requested = true;
				return;
			}
		}
		bool const matrix_fm {
			ctx.data.instrument_types[instrument.type].name.view() == "MatrixFM"
		};
		bool page_switched { };
		if (matrix_fm && input.held(&InputState::mod)
		    && input.held(&InputState::enter)
		    && (input.pressed(&InputState::left)
		        || input.pressed(&InputState::right))) {
			m_matrix_page = input.pressed(&InputState::right) ? 1 : 0;
			m_row = m_matrix_page ? 7 : 5;
			m_column = 0;
			m_parameter_scroll = 0;
			m_editor.editing = false;
			page_switched = true;
		}
		struct Layout final : InstrumentEditor {
			Layout(
			    ScreenContext &context, ParameterStore const &values, int page)
			    : ctx(context)
			    , parameters(values)
			    , page_index(page)
			{
			}

			void parameter_header(usize index) override
			{
				header_parameter = static_cast<int>(index);
			}

			struct TrackerLabel {
				int row, x;
				CL::String text;
			};
			struct TrackerCell {
				int row, column, x, parameter;
				u8 choice, maximum;
				ParameterFormatter formatter;
				EditorCellStyle style;
				void (*apply)(ParameterStore &, u8);
			};

			void tracker_label(int row, int x, CL::StringView text) override
			{
				custom = true;
				labels.push(
				    TrackerLabel { .row = row, .x = x, .text { text } });
			}

			void tracker_region(int first_row, int last_row) override
			{
				regions.push(CL::Pair<int, int> { first_row, last_row });
			}

			void tracker_parameter_automation() override
			{
				parameter_automation = true;
			}

			auto tracker_page() const -> int override { return page_index; }
			void tracker_fixed_grid() override { fixed_grid = true; }

			void tracker_parameter(int row, int column, int x, usize index,
			    ParameterFormatter formatter, EditorCellStyle style) override
			{
				custom = true;
				cells.push(TrackerCell {
				    .row = row,
				    .column = column,
				    .x = x,
				    .parameter = static_cast<int>(index),
				    .choice = 0,
				    .maximum = 0,
				    .formatter = formatter,
				    .style = style,
				    .apply = nullptr,
				});
			}

			void tracker_choice(int row, int column, int x, u8 value,
			    u8 maximum, ParameterFormatter formatter,
			    void (*apply)(ParameterStore &, u8)) override
			{
				custom = true;
				cells.push(TrackerCell {
				    .row = row,
				    .column = column,
				    .x = x,
				    .parameter = -1,
				    .choice = value,
				    .maximum = maximum,
				    .formatter = formatter,
				    .style = EditorCellStyle::Normal,
				    .apply = apply,
				});
			}

			void sample_file_header() override { file = true; }
			void parameter_columns(usize index) override
			{
				first = static_cast<int>(index);
			}

			auto drawing() const -> bool override { return render_custom; }

			auto value(usize index) const -> u8 override
			{
				return parameters.get(index);
			}

			void text(CL::StringView text, float x, float y) override
			{
				if (render_custom)
					draw_text(ctx, text, { x, y }, ctx.palette.foreground);
			}

			void bar(u8 value, u8 min, u8 max, float x, float y,
			    float width) override
			{
				if (!render_custom || max <= min || width <= 0)
					return;

				auto const muted { ctx.palette.muted };
				ctx.renderer.draw_rectangle_outline(
				    muted, { x, y }, { width, 8 });
				float const amount {
					float(CL::Math::clamp(value, min, max) - min) / (max - min),
				};
				if (width > 2)
					ctx.renderer.draw_rectangle(ctx.palette.accent,
					    { x + 1, y + 1 }, { (width - 2) * amount, 6 });
			}
			ScreenContext &ctx;
			ParameterStore const &parameters;
			CL::ArrayList<CL::Pair<int, int>> regions;
			CL::ArrayList<TrackerLabel> labels;
			CL::ArrayList<TrackerCell> cells;
			bool custom { };
			bool fixed_grid { };
			int page_index { };
			bool parameter_automation { };
			bool render_custom { };
			int header_parameter { -1 };
			int first { };
			bool file { };
		} layout(ctx, instrument.parameters, m_matrix_page);
		ctx.data.instrument_types[instrument.type].edit(layout);
		int const count { static_cast<int>(instrument.parameters.size()) };
		int const first { layout.first };
		int const columns_height { (count - first + 1) / 2 };
		int max_row { 4 + columns_height };
		if (layout.custom) {
			max_row = 5;
			for (auto const &cell : layout.cells.iter())
				max_row = CL::Math::max(max_row, cell.row + 5);
		}

		if (layout.fixed_grid) {
			m_parameter_scroll = 0;
			auto select = [&](int row, int desired_x) {
				Layout::TrackerCell const *best { nullptr };
				int best_distance { 100000 };
				for (auto const &cell : layout.cells.iter()) {
					if (cell.row != row)
						continue;
					int const distance { CL::Math::abs(cell.x - desired_x) };
					if (!best || distance < best_distance) {
						best = &cell;
						best_distance = distance;
					}
				}
				if (best) {
					m_row = row + 5;
					m_column = best->column;
				}
			};
			Layout::TrackerCell const *current { nullptr };
			for (auto const &cell : layout.cells.iter())
				if (cell.row == m_row - 5 && cell.column == m_column)
					current = &cell;
			if (!current && m_row >= 5) {
				select(CL::Math::clamp(m_row - 5, 0, 15), 0);
				for (auto const &cell : layout.cells.iter())
					if (cell.row == m_row - 5 && cell.column == m_column)
						current = &cell;
			}
			if (!input.held(&InputState::mod) && !input.held(&InputState::enter)
			    && !input.held(&InputState::alt)) {
				if (m_row < 5) {
					if (input.repeated(&InputState::up) && m_row > 0)
						--m_row;
					if (input.repeated(&InputState::down)) {
						if (m_row < 3)
							++m_row;
						else
							select(m_matrix_page ? 2 : 0, 0);
					}
					if (m_row == 1 && input.repeated(&InputState::left)
					    && m_character > 0)
						--m_character;
					if (m_row == 1 && input.repeated(&InputState::right)
					    && m_character < 11)
						++m_character;
				} else if (current) {
					int const x { current->x };
					int const row { current->row };
					if (input.repeated(&InputState::left)
					    || input.repeated(&InputState::right)) {
						bool const right { input.repeated(&InputState::right) };
						Layout::TrackerCell const *best { nullptr };
						for (auto const &cell : layout.cells.iter()) {
							if (cell.row != row
							    || (right ? cell.x <= x : cell.x >= x))
								continue;
							if (!best
							    || CL::Math::abs(cell.x - x)
							        < CL::Math::abs(best->x - x))
								best = &cell;
						}
						if (best)
							m_column = best->column;
					} else if (input.repeated(&InputState::up)
					    || input.repeated(&InputState::down)) {
						int const direction {
							input.repeated(&InputState::down) ? 1 : -1
						};
						bool found { false };
						for (int next { row + direction };
						    next >= 0 && next < 16; next += direction) {
							for (auto const &cell : layout.cells.iter())
								if (cell.row == next) {
									found = true;
									break;
								}
							if (found) {
								select(next, x);
								break;
							}
						}
						if (!found && direction < 0
						    && m_selection.mode == SelectionMode::None)
							m_row = 3;
					}
				}
			}
		} else if (layout.custom) {
			auto has_row = [&](int row) {
				for (auto const &cell : layout.cells.iter())
					if (cell.row + 5 == row)
						return true;
				return false;
			};
			if (m_row > max_row)
				m_row = max_row;
			if (m_row >= 4 && m_row < 5)
				m_row = 5;
			if (m_row >= 5 && !has_row(m_row))
				while (m_row > 5 && !has_row(m_row))
					--m_row;
			if (m_row < 5)
				m_parameter_scroll = 0;
			if (!input.held(&InputState::mod) && !input.held(&InputState::enter)
			    && !input.held(&InputState::alt)) {
				if (input.repeated(&InputState::up) && m_row > 0) {
					int next { m_row - 1 };
					while (next >= 4 && !has_row(next))
						--next;
					if (next >= 5 || m_selection.mode == SelectionMode::None)
						m_row = next;
				}
				if (input.repeated(&InputState::down) && m_row < max_row) {
					int next { m_row + 1 };
					while (next <= max_row && next >= 4 && !has_row(next))
						++next;
					if (next <= max_row)
						m_row = next;
				}
				if (m_row == 1) {
					if (input.repeated(&InputState::left) && m_character > 0)
						--m_character;
					if (input.repeated(&InputState::right) && m_character < 11)
						++m_character;
				} else if (m_row >= 5) {
					if (input.repeated(&InputState::left))
						--m_column;
					if (input.repeated(&InputState::right))
						++m_column;
				}
			}
			if (m_row >= 5) {
				int last_column { };
				for (auto const &cell : layout.cells.iter())
					if (cell.row == m_row - 5)
						last_column = CL::Math::max(last_column, cell.column);
				m_column = CL::Math::clamp(m_column, 0, last_column);
				int const selected_row { m_row - 5 };
				if (selected_row < m_parameter_scroll)
					m_parameter_scroll = selected_row;
				if (selected_row >= m_parameter_scroll + 16)
					m_parameter_scroll = selected_row - 15;
				for (auto const &region : layout.regions.iter()) {
					if (selected_row < region.first
					    || selected_row > region.second
					    || region.second - region.first >= 16)
						continue;
					if (region.second >= m_parameter_scroll + 16)
						m_parameter_scroll = region.second - 15;
					if (region.first < m_parameter_scroll)
						m_parameter_scroll = region.first;
				}
			}
		} else {
			if (!input.held(&InputState::mod) && !input.held(&InputState::enter)
			    && !input.held(&InputState::alt)) {
				if (input.repeated(&InputState::up) && m_row > 0
				    && (m_row > 5 || m_selection.mode == SelectionMode::None))
					--m_row;
				if (input.repeated(&InputState::down) && m_row < max_row)
					++m_row;
				if (m_row == 1) {
					if (input.repeated(&InputState::left) && m_character > 0)
						--m_character;
					if (input.repeated(&InputState::right) && m_character < 11)
						++m_character;
				} else if (m_row >= 5) {
					if (input.repeated(&InputState::left))
						m_column = 0;
					if (input.repeated(&InputState::right))
						m_column = 1;
				}
			}
			if (m_row > max_row)
				m_row = max_row;
			constexpr int visible_rows { 11 };
			if (m_row >= 5) {
				int const selected_row { m_row - 5 };
				if (selected_row < m_parameter_scroll)
					m_parameter_scroll = selected_row;
				if (selected_row >= m_parameter_scroll + visible_rows)
					m_parameter_scroll = selected_row - visible_rows + 1;
			}
			if (columns_height <= visible_rows)
				m_parameter_scroll = 0;
		}

		if (m_row == 0 && !input.held(&InputState::mod)
		    && !input.held(&InputState::enter)
		    && !input.held(&InputState::alt)) {
			if (input.repeated(&InputState::left))
				m_preset_button = false;
			if (input.repeated(&InputState::right))
				m_preset_button = true;
		}

		int parameter { -1 };
		Layout::TrackerCell const *selected_cell { nullptr };
		if (layout.custom && m_row >= 5) {
			for (auto const &cell : layout.cells.iter())
				if (cell.row == m_row - 5 && cell.column == m_column) {
					selected_cell = &cell;
					parameter = cell.parameter;
					break;
				}
		} else if (!layout.custom && m_row >= 5) {
			parameter = first + (m_row - 5) + m_column * columns_height;
			if (parameter >= count) {
				m_column = 0;
				parameter = first + m_row - 5;
			}
		}

		if (m_row >= 5) {
			int selection_rows { CL::Math::min(max_row - 4, 256) };
			int selection_columns { layout.custom ? 1 : 2 };
			if (layout.custom)
				for (auto const &cell : layout.cells.iter())
					selection_columns
					    = CL::Math::max(selection_columns, cell.column + 1);
			selection_columns = CL::Math::min(selection_columns, 32);
			Cursor selection_cursor { .row = m_row - 5, .column = m_column };
			auto find_cell { [&](int row,
				                 int column) -> Layout::TrackerCell const * {
				for (auto const &cell : layout.cells.iter())
					if (cell.row == row && cell.column == column)
						return &cell;
				return nullptr;
			} };
			m_selection.update(
			    ctx, selection_cursor, selection_rows, selection_columns,
			    [&](int row, int column) -> GridClipboard::Cell {
				    if (layout.custom) {
					    auto const *cell { find_cell(row, column) };
					    if (!cell)
						    return { };
					    if (cell->parameter >= 0)
						    return { .value
							    = instrument.parameters.get(cell->parameter),
							    .kind = 14 };
					    if (cell->apply)
						    return { .value = cell->choice, .kind = 15 };
					    return { };
				    }
				    int const index { first + row + column * columns_height };
				    if (index >= count)
					    return { };
				    return { .value = instrument.parameters.get(index),
					    .kind = 14 };
			    },
			    [&](int row, int column, GridClipboard::Cell value) {
				    int index { first + row + column * columns_height };
				    if (layout.custom) {
					    auto const *cell { find_cell(row, column) };
					    if (!cell)
						    return;
					    if (cell->parameter < 0) {
						    if (cell->apply)
							    cell->apply(instrument.parameters,
							        CL::Math::min(value.value, cell->maximum));
						    return;
					    }
					    index = cell->parameter;
				    }
				    auto const &def { instrument.parameters.definition(index) };
				    instrument.parameters.set(
				        index, CL::Math::clamp(value.value, def.min, def.max));
			    },
			    [&](int row, int column) {
				    int index { first + row + column * columns_height };
				    if (layout.custom) {
					    auto const *cell { find_cell(row, column) };
					    if (!cell || cell->parameter < 0)
						    return;
					    index = cell->parameter;
				    }
				    if (index >= 0 && index < count)
					    instrument.parameters.reset_value(index);
			    },
			    false);
		} else {
			m_selection.mode = SelectionMode::None;
		}

		if (page_switched || m_selection.mode != SelectionMode::None) {
			// Selection and page shortcuts must not also edit the selected
			// value.
		} else if (m_row == 0 && m_preset_button) {
			if (input.pressed(&InputState::enter)
			    && !input.held(&InputState::mod)
			    && !input.held(&InputState::alt)) {
				ctx.data.preset_picker_instrument = m_id;
				ctx.data.preset_picker_requested = true;
			}
		} else if (m_row == 0 && input.held(&InputState::enter)) {
			int type { static_cast<int>(instrument.type) };
			if (input.repeated(&InputState::left))
				--type;
			if (input.repeated(&InputState::right))
				++type;
			int const types {
				static_cast<int>(ctx.data.instrument_types.size()),
			};
			type = (type + types) % types;
			if (static_cast<usize>(type) != instrument.type) {
				bool const was_sf2 {
					ctx.data.instrument_types[instrument.type].name.view()
					== "SF2Synth"
				};
				bool const is_sf2 { ctx.data.instrument_types[type].name.view()
					== "SF2Synth" };
				if (was_sf2 != is_sf2) {
					instrument.sample_path = CL::Path();
					SampleData empty;
					empty.generation = instrument.sample.generation + 1;
					instrument.sample = CL::move(empty);
				}
				instrument.type = type;
				ctx.data.sidebar_hidden
				    = ctx.data.instrument_types[type].name.view() == "MatrixFM";
				m_parameter_scroll = 0;
				instrument.parameters.reset(
				    ctx.data.instrument_types[type].parameters);
				return;
			}
		} else if (m_row == 1 && input.held(&InputState::enter)) {
			char chars[12];

			for (int i { 0 }; i < 12; ++i)
				chars[i] = i < static_cast<int>(instrument.name.size())
				    ? instrument.name.data()[i]
				    : ' ';
			int value { chars[m_character] };
			if (input.repeated(&InputState::up)
			    || input.repeated(&InputState::right))
				++value;
			if (input.repeated(&InputState::down)
			    || input.repeated(&InputState::left))
				--value;
			if (GridEditor::reset_pressed(input))
				value = ' ';
			if (value < 32)
				value = 126;
			if (value > 126)
				value = 32;
			chars[m_character] = static_cast<char>(value);
			int length { 12 };

			while (length && chars[length - 1] == ' ')
				--length;
			instrument.name
			    = CL::FixedString<12>(CL::StringView(chars, length));
		} else if (m_row == 2) {
			m_editor.update_bool(input, instrument.transpose, true);
		} else if (m_row == 3) {
			m_editor.update(
			    input, 0, instrument.table_tick,
			    [&](u8 v) { instrument.table_tick = v; },
			    [&] { instrument.table_tick = 1; });
		} else {
			if (m_row == 4 && layout.file && input.pressed(&InputState::enter)
			    && !input.held(&InputState::mod)) {
				bool const sf2 {
					ctx.data.instrument_types[instrument.type].name.view()
					== "SF2Synth"
				};
				ctx.data.file_picker_title = sf2 ? "Select SF2" : "Select WAV";
				ctx.data.file_picker_extension = sf2 ? ".sf2" : ".wav";
				ctx.data.file_picker_initial_directory
				    = ctx.data.file_manager_directory;
				ctx.data.file_picker_requested = true;
			}

			if (m_row == 4 && layout.header_parameter >= 0)
				parameter = layout.header_parameter;
			if (selected_cell && selected_cell->apply) {
				m_editor.update(
				    input, 0, selected_cell->choice,
				    [&](u8 v) {
					    selected_cell->apply(instrument.parameters, v);
				    },
				    [&] { }, selected_cell->maximum, 0,
				    selected_cell->maximum > 15 ? 8 : 1);
			} else if (parameter >= 0 && parameter < count) {
				auto const &def { instrument.parameters.definition(parameter) };
				m_editor.update(
				    input, 0, instrument.parameters.get(parameter),
				    [&](u8 v) { instrument.parameters.set(parameter, v); },
				    [&] { instrument.parameters.reset_value(parameter); },
				    def.max, def.min, layout.custom && def.max <= 15 ? 1 : 16);
			}
		}

		auto const fg { ctx.palette.foreground };
		auto const muted { ctx.palette.muted };
		auto line {
			[&](CL::StringView label, CL::StringView text, int row, float x,
			    float y) {
			    draw_text(ctx, label, { x, y }, fg);
			    GridCell { ctx, { x + 80, y },
				    m_row == row && (row != 0 || !m_preset_button) }
			        .text(text);
			},
		};

		auto const &type { ctx.data.instrument_types[instrument.type] };
		auto const type_name { CL::format("[{}]", type.name) };
		line("Instr.:", type_name.view(), 0, 16, 40);
		float const button_x { 104.f
			+ ctx.renderer.measure_string(type_name.view()).x() };
		GridCell { ctx, { button_x, 40 }, m_row == 0 && m_preset_button }.text(
		    "[P]");
		draw_text(ctx, "Name:", { 16, 52 }, fg);
		draw_text(ctx, "[", { 96, 52 }, fg);
		draw_text(ctx, "]", { 200, 52 }, fg);

		for (int i { 0 }; i < 12; ++i) {
			char c {
				i < static_cast<int>(instrument.name.size())
				    ? instrument.name.data()[i]
				    : '-',
			};
			GridCell { ctx, { 104.f + 8.f * i, 52 },
				m_row == 1 && m_character == i }
			    .text(CL::StringView(&c, 1),
			        i >= static_cast<int>(instrument.name.size()));
		}

		line("Transp:", instrument.transpose ? "ON" : "OFF", 2, 16, 64);
		auto const speed { CL::format("{:02X}", instrument.table_tick) };
		line("Tbl. Tic:", speed.view(), 3, 144, 64);
		if (m_row == 3) {
			u8 const tic { instrument.table_tick };
			if (tic == 0)
				ctx.data.status_hint = "Table: advance on trigger";
			else if (tic <= 0xfb)
				ctx.data.status_hint
				    = CL::format("Table: every {} tick(s)", tic);
			else if (tic == 0xfc)
				ctx.data.status_hint = "Table: select row by octave";
			else if (tic == 0xfd)
				ctx.data.status_hint = "Table: select row by velocity";
			else if (tic == 0xfe)
				ctx.data.status_hint = "Table: select row by note";
			else
				ctx.data.status_hint = "Table: advance at 200 Hz";
		}

		if (layout.header_parameter >= 0) {
			auto const &definition {
				instrument.parameters.definition(layout.header_parameter),
			};
			auto text {
				definition.format(
				    instrument.parameters.get(layout.header_parameter)),
			};
			auto const label { CL::format("{}:", definition.name) };
			line(label.view(), text.view(), 4, 16, 76);
		} else if (layout.file) {
			auto const filename { instrument.sample_path.file_name() };
			auto text { filename ? *filename : CL::StringView("-") };
			if (text.size() > 25)
				text = text.substring(0, 25);
			line("File:", text, 4, 16, 76);
		}

		m_parameter_field.alignment = FieldAlignment::Left;
		m_parameter_field.value_gap = 8;
		SelectionOutline selection_outline;

		constexpr int visible_parameter_rows { 11 };
		for (int i { first }; !layout.custom && i < count; ++i) {
			int const position { i - first };
			int const column { position / columns_height };
			int const row { position % columns_height };
			if (row < m_parameter_scroll
			    || row >= m_parameter_scroll + visible_parameter_rows)
				continue;

			float const x { 16.f + 136.f * column };
			float const y { 100.f + 12.f * (row - m_parameter_scroll) };
			auto const &def { instrument.parameters.definition(i) };
			draw_text(ctx, def.short_name.view(), { x, y }, muted);
			bool const selected { m_row == row + 5 && m_column == column };
			if (m_selection.contains(row, column,
			        Cursor { .row = m_row - 5, .column = m_column }))
				selection_outline.include({ x + 30, y - 2 }, { 20, 12 });
			if (selected) {
				auto const formatter { def.format };
				auto value { instrument.parameters.get(i) };
				auto name { def.name };
				auto program_name { CL::String() };
				if (i == 0
				    && ctx.data.instrument_types[instrument.type].name.view()
				        == "SF2Synth"
				    && value < instrument.sample.soundfont_program_names.size())
					program_name = CL::String(
					    instrument.sample.soundfont_program_names[value]
					        .view());
				m_parameter_field.hint
				    = CL::Function<CL::String(CL::StringView) const>(
				        [formatter, value, name,
				            program_name = CL::move(program_name)](
				            CL::StringView) {
					        if (!program_name.is_empty())
						        return CL::format("{}: {} ({})", name,
						            formatter(value), program_name);
					        return CL::format("{}: {}", name, formatter(value));
				        });
			}

			m_parameter_field.draw(ctx, { x + 32, y },
			    instrument.parameters.get(i),
			    selected && m_selection.mode == SelectionMode::None);
		}

		if (layout.custom) {
			for (auto const &label : layout.labels.iter()) {
				if (label.row < m_parameter_scroll
				    || label.row >= m_parameter_scroll + 16)
					continue;
				draw_text(ctx, label.text.view(),
				    { 16.f + label.x,
				        84.f + 10.f * (label.row - m_parameter_scroll) },
				    muted);
			}
			for (auto const &cell : layout.cells.iter()) {
				if (cell.row < m_parameter_scroll
				    || cell.row >= m_parameter_scroll + 16)
					continue;
				bool const selected { m_row == cell.row + 5
					&& m_column == cell.column };
				u8 const value { cell.parameter >= 0
					    ? instrument.parameters.get(cell.parameter)
					    : cell.choice };
				if (m_selection.contains(cell.row, cell.column,
				        Cursor { .row = m_row - 5, .column = m_column })) {
					float width { 16 };
					if (cell.formatter) {
						auto const formatted { cell.formatter(value) };
						width
						    = ctx.renderer.measure_string(formatted.view()).x();
					}
					selection_outline.include(
					    { 14.f + cell.x,
					        82.f + 10.f * (cell.row - m_parameter_scroll) },
					    { width + 4, 12 });
				}
				CL::Option<CL::Color<>> color;
				if (cell.style == EditorCellStyle::Feedback)
					color = ctx.palette.secondary;
				bool const inactive { cell.style == EditorCellStyle::Matrix
					&& value == 0 };
				GridCell display { ctx,
					{ 16.f + cell.x,
					    84.f + 10.f * (cell.row - m_parameter_scroll) },
					selected && m_selection.mode == SelectionMode::None,
					color };
				if (cell.formatter) {
					auto const formatted { cell.formatter(value) };
					display.text(formatted.view(), inactive);
				} else
					display.byte(value, inactive);
				if (selected) {
					if (cell.parameter >= 0) {
						auto const &def { instrument.parameters.definition(
							cell.parameter) };
						auto const formatted { cell.formatter
							    ? cell.formatter(value)
							    : def.format(value) };
						if (layout.parameter_automation)
							ctx.data.status_hint = CL::format(
							    "{}: {} / FX {:02X}", def.name, formatted,
							    effect_parameter_base + cell.parameter);
						else
							ctx.data.status_hint
							    = CL::format("{}: {}", def.name, formatted);
					} else if (!layout.fixed_grid)
						ctx.data.status_hint = "Enter + arrows: choose";
				}
			}
		}

		if (!layout.custom) {
			layout.render_custom = true;
			ctx.data.instrument_types[instrument.type].edit(layout);
		}
		selection_outline.draw(ctx);
		if (importer.load && m_row == 0 && !m_preset_button && !import_result)
			ctx.data.status_hint
			    = CL::format("{} voice {}: Mod+Enter+Up/Down; Alt+Enter import",
			        importer.description, m_import_index + 1);
		if (m_row == 4 && parameter >= 0 && parameter < count) {
			auto const &def { instrument.parameters.definition(parameter) };
			auto const formatted { def.format(
				instrument.parameters.get(parameter)) };
			ctx.data.status_hint = CL::format("{}: {}", def.name, formatted);
		}
		if (m_selection.mode != SelectionMode::None)
			ctx.data.status_hint
			    = CL::format("Selection: {}", m_selection.name());
	}

private:
	InstrumentId m_id;
	int m_row { }, m_column { }, m_character { }, m_parameter_scroll { },
	    m_matrix_page { };
	unsigned m_import_index { };
	bool m_preset_button { };
	GridEditor m_editor;
	GridSelection m_selection;
	ByteField m_parameter_field;
};

export struct TableScreen final : Screen {
	using EnterArg = InstrumentId;
	auto name() const -> CL::StringView override { return "Table"; }

	auto shorthand() const -> char override { return 'T'; }

	auto instrument_focus() -> InstrumentId * override { return &m_id; }
	auto identifier() const -> CL::Option<u8> override { return m_id.value; }

	void enter(InstrumentId id)
	{
		m_id = id;
		m_cursor = { };
		m_selection.mode = SelectionMode::None;
	}

	auto selected_instrument(AppData const &) const -> CL::Option<InstrumentId>
	{
		return m_id;
	}

	void tick(ScreenContext &ctx) override
	{
		auto &instrument { ctx.data.project.instruments[m_id.value] };
		auto &table { instrument.table };
		int const previous_column { m_cursor.column };
		m_selection.update(
		    ctx, m_cursor, ProjectData::pattern_rows + 1, 8,
		    [&](int row, int column) -> GridClipboard::Cell {
			    if (row == ProjectData::pattern_rows) {
				    if (column < 2 || (column & 1))
					    return { };
				    return { .value
					    = instrument.table_fx_rates[(column - 2) / 2],
					    .kind = 13 };
			    }
			    auto const &step { table[row] };
			    if (column == 0)
				    return { .value = step.transpose,
					    .extra = static_cast<u8>(step.transpose_set),
					    .kind = 9 };
			    if (column == 1)
				    return { .value = step.volume, .kind = 10 };
			    auto const &effect { step.effects[(column - 2) / 2] };
			    return { .value
				    = (column - 2) % 2 == 0 ? effect.id : effect.parameter,
				    .kind = static_cast<u8>(7 + (column - 2) % 2) };
		    },
		    [&](int row, int column, GridClipboard::Cell cell) {
			    if (row == ProjectData::pattern_rows) {
				    instrument.table_fx_rates[(column - 2) / 2] = cell.value;
				    return;
			    }
			    auto &step { table[row] };
			    if (column == 0) {
				    step.transpose = cell.value;
				    step.transpose_set = cell.extra;
			    } else if (column == 1)
				    step.volume = cell.value;
			    else {
				    auto &effect { step.effects[(column - 2) / 2] };
				    if ((column - 2) % 2 == 0)
					    effect.id = cell.value;
				    else
					    effect.parameter = cell.value;
			    }
		    },
		    [&](int row, int column) {
			    if (row == ProjectData::pattern_rows) {
				    if (column >= 2 && !(column & 1))
					    instrument.table_fx_rates[(column - 2) / 2] = 1;
				    return;
			    }
			    auto &step { table[row] };
			    if (column == 0)
				    step.transpose_set = false;
			    else if (column == 1)
				    step.volume = empty_value;
			    else {
				    auto &effect { step.effects[(column - 2) / 2] };
				    if ((column - 2) % 2 == 0)
					    effect = { };
				    else
					    effect.parameter = 0;
			    }
		    });
		if (m_selection.mode == SelectionMode::None)
			m_cursor.update(ctx.input, ProjectData::pattern_rows + 1, 8);
		if (m_cursor.row == ProjectData::pattern_rows) {
			if (m_cursor.column < 2)
				m_cursor.column = 2;
			if (m_cursor.column & 1)
				m_cursor.column += previous_column > m_cursor.column ? -1 : 1;
			if (m_cursor.column > 6)
				m_cursor.column = 6;
			int const fx { (m_cursor.column - 2) / 2 };
			auto &rate { instrument.table_fx_rates[fx] };
			if (m_selection.mode == SelectionMode::None)
				m_editor.update(
				    ctx.input, m_cursor.column, rate,
				    [&](u8 value) { rate = value; }, [&] { rate = 1; }, 255, 1);
			ctx.data.status_hint
			    = CL::format("FX{} rate: {} ticks", fx + 1, rate);
		} else {
			auto &step { table[m_cursor.row] };
			int const column { m_cursor.column };
			if (column >= 2) {
				auto const &effect { step.effects[(column - 2) / 2] };
				if (effect.id == effect_hop) {
					ctx.data.status_hint
					    = CL::format("HOP: FX column jumps to row {:X}",
					        effect.parameter & 15);
				} else if (effect.id == effect_tho) {
					ctx.data.status_hint
					    = CL::format("THO: all columns jump to row {:X}",
					        effect.parameter & 15);
				} else if (effect.id == effect_volume) {
					ctx.data.status_hint = "VOL: set voice volume";
				} else if (effect.id >= effect_parameter_base
				    && effect.id < effect_parameter_limit) {
					usize const parameter { usize(
						effect.id - effect_parameter_base) };
					if (ctx.data.instrument_types[instrument.type].name.view()
					    == "MatrixFM")
						ctx.data.status_hint = CL::format("Set {}",
						    instrument.parameters.definition(parameter).name);
					else
						ctx.data.status_hint = "MatrixFM parameter automation";
				} else {
					ctx.data.status_hint
					    = "FX codes: 00 VOL, 01 HOP, 02 THO, 10-CE MatrixFM";
				}
			}

			int max_value { 255 };
			if (column == 1)
				max_value = 127;
			else if (column >= 2 && column % 2 == 0)
				max_value = 254;

			CL::Option<u8> current;
			if (column == 0) {
				current = step.transpose_set ? CL::Option<u8> { step.transpose }
				                             : CL::Option<u8> { };
			} else if (column == 1) {
				current = step.volume == empty_value
				    ? CL::Option<u8> { }
				    : CL::Option<u8> { step.volume };
			} else {
				auto const &effect { step.effects[(column - 2) / 2] };
				if (effect.id != empty_value)
					current
					    = (column - 2) % 2 == 0 ? effect.id : effect.parameter;
			}

			if (m_selection.mode == SelectionMode::None)
				m_editor.update(
				    ctx.input, column, current,
				    [&](u8 value) {
					    if (column == 0) {
						    step.transpose = value;
						    step.transpose_set = true;
					    } else if (column == 1)
						    step.volume = value;
					    else {
						    auto &effect { step.effects[(column - 2) / 2] };
						    if ((column - 2) % 2 == 0)
							    effect.id = value;
						    else if (effect.id != empty_value)
							    effect.parameter = value;
					    }
				    },
				    [&] {
					    if (column == 0)
						    step.transpose_set = false;
					    else if (column == 1)
						    step.volume = empty_value;
					    else {
						    auto &effect { step.effects[(column - 2) / 2] };
						    if ((column - 2) % 2 == 0)
							    effect = { };
						    else if (effect.id != empty_value)
							    effect.parameter = 0;
					    }
				    },
				    max_value);
		}

		draw_grid(
		    ctx, m_cursor, table_columns, ProjectData::pattern_rows + 1,
		    [&](int row, int col, GridCell cell) {
			    if (row == ProjectData::pattern_rows) {
				    if (col >= 2 && !(col & 1))
					    cell.byte(instrument.table_fx_rates[(col - 2) / 2]);
				    return;
			    }

			    auto const &item { table[row] };
			    if (ctx.data.playing
			        && (col == 0 || (col >= 2 && !(col & 1)))) {
				    for (auto const &head : ctx.data.playheads.iter()) {
					    bool matching_row {
						    col == 0 ? head.table_row == row
						             : head.table_fx_rows[(col - 2) / 2] == row,
					    };
					    if (head.table_active
					        && head.table_instrument.value == m_id.value
					        && matching_row) {
						    ctx.renderer.draw_glyph(ctx.palette.play_indicator,
						        ctx.font, U'▸',
						        { cell.pos.x() - 8, cell.pos.y() });
						    break;
					    }
				    }
			    }

			    if (col == 0) {
				    cell.byte(item.transpose_set
				            ? CL::Option<u8> { item.transpose }
				            : CL::Option<u8> { });
			    } else if (col == 1) {
				    cell.byte(item.volume == empty_value
				            ? CL::Option<u8> { }
				            : CL::Option<u8> { item.volume });
			    } else {
				    auto const &effect { item.effects[(col - 2) / 2] };
				    if ((col - 2) % 2 == 0) {
					    cell.effect_name(effect);
				    } else {
					    cell.byte(effect.id != empty_value ? effect.parameter
					                                       : u8 { 0 });
				    }
			    }
		    },
		    0, true, false, true, &m_selection);
	}

private:
	InstrumentId m_id;
	Cursor m_cursor;
	GridSelection m_selection;
	GridEditor m_editor { .last = { 0, 0x7f } };
};

export struct InstrumentModsScreen final : Screen {
	using EnterArg = InstrumentId;

	auto name() const -> CL::StringView override { return "Instrument Mods"; }
	auto shorthand() const -> char override { return 'M'; }
	auto instrument_focus() -> InstrumentId * override { return &m_id; }
	auto identifier() const -> CL::Option<u8> override { return m_id.value; }
	void enter(InstrumentId id) { m_id = id; }
	auto selected_instrument(AppData const &) const -> CL::Option<InstrumentId>
	{
		return m_id;
	}

	void tick(ScreenContext &ctx) override
	{
		auto &instrument { ctx.data.project.instruments[m_id.value] };
		auto &mods { instrument.mods };
		bool const matrix_fm {
			ctx.data.instrument_types[instrument.type].name.view() == "MatrixFM"
		};
		u8 const target_limit { matrix_fm
			    ? static_cast<u8>(instrument_parameter_modulation_limit - 1)
			    : u8 { 10 } };
		m_cursor.update(ctx.input, 4, 7);
		struct Field {
			CL::StringView label;
			u8 *value;
			u8 limit;
			u8 initial;
		};
		auto fields = [target_limit](InstrumentMod &m, Field(&f)[7]) {
			f[0] = { "MOD", &m.type, 6, 0 };
			if (!m.type)
				return 1;

			f[1] = { "DEST", &m.target, target_limit, 0 };
			f[2] = { "AMT", &m.depth, 255, 255 };

			switch (static_cast<ModType>(m.type)) {
			case ModType::Ahd:
			case ModType::Trig:
				f[3] = { "ATK", &m.attack, 255, 0 };
				f[4] = { "HOLD", &m.hold, 255, 0 };
				f[5] = { "DEC", &m.decay, 255, 24 };
				if (m.type == 5) {
					f[6] = { "SRC", &m.source, 135, 0 };
					return 7;
				}

				return 6;
			case ModType::Adsr:
				f[3] = { "ATK", &m.attack, 255, 0 };
				f[4] = { "DEC", &m.decay, 255, 24 };
				f[5] = { "SUS", &m.sustain, 255, 192 };
				f[6] = { "REL", &m.release, 255, 24 };
				return 7;
			case ModType::Drum:
				f[3] = { "PEAK", &m.peak, 255, 16 };
				f[4] = { "BODY", &m.hold, 255, 0 };
				f[5] = { "DEC", &m.decay, 255, 24 };
				return 6;
			case ModType::Lfo:
				f[3] = { "OSC", &m.oscillator, 19, 0 };
				f[4] = { "TRIG", &m.trigger, 3, 1 };
				f[5] = { "FREQ", &m.frequency, 255, 4 };
				return 6;
			case ModType::Tracking:
				f[2] = { "SRC", &m.source, 2, 0 };
				f[3] = { "LVAL", &m.low, 127, 0 };
				f[4] = { "HVAL", &m.high, 127, 127 };
				return 5;
			default:
				return 1;
			}
		};
		auto &mod { mods[m_cursor.row] };
		Field selected[7] { };
		int count { fields(mod, selected) };
		m_cursor.column = CL::Math::min(m_cursor.column, count - 1);
		auto field { selected[m_cursor.column] };
		m_editor.update(
		    ctx.input, m_cursor.column, *field.value,
		    [&](u8 value) {
			    if (field.value == &mod.type && value != mod.type) {
				    mod = { };
				    mod.type = value;
			    } else
				    *field.value = value;
		    },
		    [&] { *field.value = field.initial; }, field.limit, 0,
		    field.limit < 20 ? 1 : 16);
		if (ctx.input.held(&InputState::mod)) {
			if (ctx.input.pressed(&InputState::alt))
				m_copy = mod;
			if (ctx.input.pressed(&InputState::enter) && m_copy)
				mod = *m_copy;
		}

		constexpr CL::StringView types[] {
			"OFF",
			"AHD",
			"ADSR",
			"DRUM",
			"LFO",
			"TRIG",
			"TRAK",
		};
		constexpr CL::StringView targets[] {
			"VOL",
			"PAN",
			"CUT",
			"RES",
			"DRY",
			"CHO",
			"DLY",
			"REV",
			"MAMT",
			"MRAT",
			"MBTH",
		};
		constexpr CL::StringView shapes[] {
			"TRI",
			"SIN",
			"R DN",
			"R UP",
			"E DN",
			"E UP",
			"S DN",
			"S UP",
			"RAND",
			"DRNK",
			"TRIT",
			"SINT",
			"RDT",
			"RUT",
			"EDT",
			"EUT",
			"SDT",
			"SUT",
			"RNDT",
			"DRKT",
		};
		constexpr CL::StringView triggers[] { "FREE", "RTRG", "HOLD", "ONCE" };
		constexpr CL::StringView sources[] { "NOTE", "VEL", "TAKE" };

		for (int row { }; row < 4; ++row) {
			auto &slot { mods[row] };
			Field f[7] { };
			int const n { fields(slot, f) };
			float const y { 40.f + row * 42.f };

			for (int c { }; c < n; ++c) {
				float const x { 8.f + c * 44.f };
				auto const v { *f[c].value };
				draw_text(ctx, f[c].label, { x, y }, ctx.palette.muted);
				GridCell cell {
					ctx,
					{ x, y + 12 },
					m_cursor.row == row && m_cursor.column == c,
				};
				if (c == 0)
					cell.text(types[v]);
				else if (c == 1) {
					if (v < instrument_parameter_modulation_base)
						cell.text(targets[v]);
					else if (usize(v - instrument_parameter_modulation_base)
					    < instrument.parameters.size())
						cell.text(instrument.parameters
						        .definition(
						            v - instrument_parameter_modulation_base)
						        .short_name.view());
					else
						cell.text("N/A");
				} else if (f[c].value == &slot.oscillator)
					cell.text(shapes[v]);
				else if (f[c].value == &slot.trigger)
					cell.text(triggers[v]);
				else if (slot.type == 6 && f[c].value == &slot.source)
					cell.text(sources[v]);
				else
					cell.byte(v);
			}
		}

		count = fields(mod, selected);
		m_cursor.column = CL::Math::min(m_cursor.column, count - 1);
		field = selected[m_cursor.column];
		auto value { *field.value };
		double const tick_ms {
			60000.0
			    / (ticks_per_beat
			        * ctx.data.project.project_config.get_byte("tempo")
			            .unwrap()),
		};
		auto rounded
		    = [](double n) { return static_cast<int>(n + (n < 0 ? -.5 : .5)); };
		auto &hint { ctx.data.status_hint };
		if (field.value == &mod.attack || field.value == &mod.hold
		    || field.value == &mod.decay || field.value == &mod.release) {
			hint = CL::format("{}: {} ticks / {} ms", field.label, value,
			    rounded(value * tick_ms));
		} else if (field.value == &mod.frequency) {
			int const units { CL::Math::max(1, int(value)) };
			double const period {
				units * (mod.oscillator >= 10 ? 1 : ticks_per_row) * tick_ms,
			};
			int const centihz { rounded(100000.0 / period) };
			hint = CL::format("{} ms / {}.{:02} Hz", rounded(period),
			    centihz / 100, centihz % 100);
		} else if (field.value == &mod.peak) {
			hint = CL::format("Peak: {} ms / {}% duck",
			    rounded(((value & 15) + 1) * tick_ms / 4),
			    rounded((value >> 4) * 100.0 / 15));
		} else if (field.value == &mod.depth) {
			bool const bipolar { mod.type == 4 || mod.type == 5 };
			hint = CL::format("Amount: {}%",
			    rounded(bipolar ? (int(value) - 128) * 100.0 / 128
			                    : value * 100.0 / 255));
		} else if (field.value == &mod.sustain) {
			hint = CL::format(
			    "Sustain: {}% of amount", rounded(value * 100.0 / 255));
		} else if (field.value == &mod.source) {
			if (mod.type == 5) {
				if (value < 128)
					hint = CL::format("Trigger: instrument {:02X}", value);
				else
					hint = CL::format("Trigger: track {}", int(value) - 127);
			} else {
				constexpr CL::StringView descriptions[] {
					"Track MIDI note",
					"Track note velocity",
					"Velocity replaces volume response",
				};
				hint = CL::String(descriptions[value]);
			}
		} else if (field.value == &mod.low || field.value == &mod.high) {
			hint = CL::format("{}: {} {}", field.label,
			    mod.source ? "velocity" : "MIDI note", value);
		} else if (field.value == &mod.trigger) {
			constexpr CL::StringView descriptions[] {
				"Free: loop without note reset",
				"Retrig: restart on trigger",
				"Hold: stop at end of cycle",
				"Once: return to start after cycle",
			};
			hint = CL::String(descriptions[value]);
		} else if (field.value == &mod.oscillator) {
			constexpr CL::StringView descriptions[] {
				"Triangle",
				"Sine",
				"Ramp down",
				"Ramp up",
				"Exponential down",
				"Exponential up",
				"Square down",
				"Square up",
				"Random",
				"Drunk",
			};
			hint = CL::format("{} / {} rate", descriptions[value % 10],
			    value >= 10 ? "tick" : "step");
		} else if (field.value == &mod.target) {
			if (value >= instrument_parameter_modulation_base) {
				usize const parameter { usize(
					value - instrument_parameter_modulation_base) };
				if (matrix_fm && parameter < instrument.parameters.size())
					hint = CL::format("Destination: {}",
					    instrument.parameters.definition(parameter).name);
				else
					hint = "Destination unavailable for this instrument";
			} else if (value >= 8) {
				hint = CL::format(
				    "{}: mod {}", targets[value], (m_cursor.row + 1) % 4 + 1);
			} else {
				hint = CL::format("Destination: {}", targets[value]);
			}
		} else {
			constexpr CL::StringView descriptions[] {
				"Disabled",
				"Attack / hold / decay",
				"Attack / decay / sustain / release",
				"Drum transient envelope",
				"Tempo-synced oscillator",
				"External trigger envelope",
				"Note or velocity tracking",
			};
			hint = CL::String(descriptions[value]);
		}
	}

private:
	InstrumentId m_id;
	Cursor m_cursor;
	GridEditor m_editor;
	CL::Option<InstrumentMod> m_copy;
};

export struct InstrumentPoolScreen final : Screen {
	using EnterArg = InstrumentId;
	void enter(InstrumentId id) { m_selected = id.value; }
	auto pool_selection() const -> CL::Option<InstrumentId> override
	{
		return InstrumentId { static_cast<u8>(m_selected) };
	}

	auto name() const -> CL::StringView override { return "Instrument Pool"; }

	auto shorthand() const -> char override { return 'U'; }

	auto selected_instrument(AppData const &) const -> CL::Option<InstrumentId>
	{
		return InstrumentId { static_cast<u8>(m_selected) };
	}

	void tick(ScreenContext &ctx) override
	{
		if (!ctx.input.held(&InputState::mod)
		    && !ctx.input.held(&InputState::enter)) {
			if (ctx.input.repeated(&InputState::up) && m_selected > 0)
				--m_selected;
			if (ctx.input.repeated(&InputState::down) && m_selected < 254)
				++m_selected;
		}

		constexpr int visible { 17 };
		if (m_selected < m_scroll)
			m_scroll = m_selected;
		if (m_selected >= m_scroll + visible)
			m_scroll = m_selected - visible + 1;
		auto const fg { ctx.palette.foreground };
		auto const muted { ctx.palette.muted };
		auto const accent { ctx.palette.accent };

		for (int row { m_scroll }; row < 255 && row < m_scroll + visible;
		    ++row) {
			auto const &instrument { ctx.data.project.instruments[row] };
			auto const &type { ctx.data.instrument_types[instrument.type] };
			float const y { 40.f + 12.f * (row - m_scroll) };
			bool const active { row == m_selected };
			GridCell { ctx, { 16, y }, false, active ? accent : fg }.byte(
			    static_cast<u8>(row));
			auto const display {
				instrument.name.is_empty() ? CL::StringView("------------")
				                           : instrument.name.view(),
			};
			auto name_color { active ? accent : fg };
			if (instrument.name.is_empty())
				name_color = muted;
			draw_text(ctx, display, { 48, y }, name_color);
			draw_text(
			    ctx, type.name.view(), { 184, y }, active ? accent : muted);
		}

		auto const &selected { ctx.data.project.instruments[m_selected] };
		ctx.data.status_hint = selected.name.is_empty()
		    ? CL::String("Unnamed instrument")
		    : CL::String(selected.name.view());
	}

private:
	int m_selected { }, m_scroll { };
};

}

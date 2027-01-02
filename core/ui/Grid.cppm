export module HexKit:Grid;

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

namespace HexKit {
struct Cursor {
	int row { };
	int column { };

	void update(InputManager const &input, int rows, int columns)
	{
		if (input.held(&InputState::mod) || input.held(&InputState::enter)
		    || input.held(&InputState::alt))
			return;

		auto const previous_row { row };
		auto const previous_column { column };
		if (input.repeated(&InputState::up) && row > 0)
			--row;
		if (input.repeated(&InputState::down) && row + 1 < rows)
			++row;
		if (input.repeated(&InputState::left) && column > 0)
			--column;
		if (input.repeated(&InputState::right) && column + 1 < columns)
			++column;

		if (row != previous_row || column != previous_column)
			input.mark_navigation_moved();
	}
};

enum class SelectionMode { None, Cells, Columns, Rows, Full };

struct SelectionOutline {
	float left { }, top { }, right { }, bottom { };
	bool visible { };

	void include(smath::Vec2 pos, smath::Vec2 size)
	{
		if (!visible) {
			left = pos.x();
			top = pos.y();
			right = pos.x() + size.x();
			bottom = pos.y() + size.y();
			visible = true;
			return;
		}

		left = CL::Math::min(left, pos.x());
		top = CL::Math::min(top, pos.y());
		right = CL::Math::max(right, pos.x() + size.x());
		bottom = CL::Math::max(bottom, pos.y() + size.y());
	}

	void draw(ScreenContext &ctx) const
	{
		auto &animation { ctx.cursor_animation };
		if (!visible) {
			animation.selection_visible = false;
			return;
		}

		if (!animation.selection_visible) {
			animation.selection_min = { left, top };
			animation.selection_max = { right, bottom };
			animation.selection_visible = true;
		}

		auto const blend { ctx.cursor_animation_blend() };
		animation.selection_min.x()
		    += (left - animation.selection_min.x()) * blend;
		animation.selection_min.y()
		    += (top - animation.selection_min.y()) * blend;
		animation.selection_max.x()
		    += (right - animation.selection_max.x()) * blend;
		animation.selection_max.y()
		    += (bottom - animation.selection_max.y()) * blend;
		ctx.renderer.draw_rectangle_outline(ctx.palette.accent,
		    animation.selection_min,
		    { animation.selection_max.x() - animation.selection_min.x(),
		        animation.selection_max.y() - animation.selection_min.y() });
	}
};

struct GridSelection {
	SelectionMode mode { SelectionMode::None };
	Cursor anchor { };
	bool copy_pending { };

	auto name() const -> CL::StringView
	{
		static constexpr CL::StringView names[] {
			"None",
			"Cells",
			"Columns",
			"Rows",
			"Full",
		};
		return names[static_cast<int>(mode)];
	}

	auto contains(int row, int column, Cursor const &cursor) const -> bool
	{
		if (mode == SelectionMode::None)
			return false;

		bool const in_rows { mode == SelectionMode::Columns
			|| mode == SelectionMode::Full
			|| (row >= CL::Math::min(anchor.row, cursor.row)
			    && row <= CL::Math::max(anchor.row, cursor.row)) };
		bool const in_columns { mode == SelectionMode::Rows
			|| mode == SelectionMode::Full
			|| (column >= CL::Math::min(anchor.column, cursor.column)
			    && column <= CL::Math::max(anchor.column, cursor.column)) };
		return in_rows && in_columns;
	}

	void update(ScreenContext &ctx, Cursor &cursor, int rows, int columns,
	    auto get, auto set, auto clear, bool navigate = true)
	{
		auto const &input { ctx.input };
		if (mode != SelectionMode::None && input.pressed(&InputState::alt)
		    && !input.held(&InputState::mod) && !input.held(&InputState::enter))
			copy_pending = true;

		if (input.held(&InputState::mod) && input.held(&InputState::alt)
		    && (input.pressed(&InputState::mod)
		        || input.pressed(&InputState::alt))) {
			mode = static_cast<SelectionMode>((static_cast<int>(mode) + 1) % 5);
			anchor = cursor;
			copy_pending = false;
		} else if (mode != SelectionMode::None && !input.held(&InputState::mod)
		    && input.held(&InputState::alt) && input.held(&InputState::enter)
		    && (input.pressed(&InputState::alt)
		        || input.pressed(&InputState::enter))) {
			copy_pending = false;
			for (int row { }; row < rows; ++row)
				for (int column { }; column < columns; ++column)
					if (contains(row, column, cursor))
						clear(row, column);
		} else if (mode != SelectionMode::None && copy_pending
		    && input.released(&InputState::alt)) {
			copy_pending = false;
			int const first_row { mode == SelectionMode::Columns
				        || mode == SelectionMode::Full
				    ? 0
				    : CL::Math::min(anchor.row, cursor.row) };
			int const last_row { mode == SelectionMode::Columns
				        || mode == SelectionMode::Full
				    ? rows - 1
				    : CL::Math::max(anchor.row, cursor.row) };
			int const first_column { mode == SelectionMode::Rows
				        || mode == SelectionMode::Full
				    ? 0
				    : CL::Math::min(anchor.column, cursor.column) };
			int const last_column { mode == SelectionMode::Rows
				        || mode == SelectionMode::Full
				    ? columns - 1
				    : CL::Math::max(anchor.column, cursor.column) };
			ctx.clipboard.rows = last_row - first_row + 1;
			ctx.clipboard.columns = last_column - first_column + 1;
			for (int row { first_row }; row <= last_row; ++row)
				for (int column { first_column }; column <= last_column;
				    ++column)
					ctx.clipboard.cells[row - first_row][column - first_column]
					    = get(row, column);
			mode = SelectionMode::None;
			ctx.data.status_hint = "Copied selection";
		} else if (input.held(&InputState::mod)
		    && input.pressed(&InputState::enter)
		    && !input.held(&InputState::alt)) {
			for (int row { };
			    row < ctx.clipboard.rows && cursor.row + row < rows; ++row)
				for (int column { }; column < ctx.clipboard.columns
				    && cursor.column + column < columns;
				    ++column) {
					auto const cell { ctx.clipboard.cells[row][column] };
					if (cell.kind
					    && cell.kind
					        == get(cursor.row + row, cursor.column + column)
					            .kind)
						set(cursor.row + row, cursor.column + column, cell);
				}
			ctx.data.status_hint = "Pasted selection";
		} else if (mode != SelectionMode::None && navigate) {
			cursor.update(input, rows, columns);
		}

		if (mode != SelectionMode::None) {
			ctx.data.status_hint = CL::format("Selection: {}", name());
		}
	}
};

struct EmptyCellTap {
	u64 last_ms { };
	int row { -1 }, column { -1 };
	bool was_empty { };

	auto update(InputManager const &input, Cursor const &cursor, bool empty)
	    -> bool
	{
		if (!input.pressed(&InputState::enter) || input.held(&InputState::mod))
			return false;

		auto const now_ms { input.time_ms() };
		bool const twice {
			was_empty && row == cursor.row && column == cursor.column
			    && now_ms >= last_ms && now_ms - last_ms < 400,
		};
		last_ms = now_ms;
		row = cursor.row;
		column = cursor.column;
		was_empty = empty && !twice;

		return twice;
	}
};

export struct GridEditor {
	u8 last[9] { };
	u8 value { };
	bool editing { };
	bool started_empty { };

	static auto reset_pressed(InputManager const &input) -> bool
	{
		return input.held(&InputState::enter)
		    && (input.pressed(&InputState::alt)
		        || (input.pressed(&InputState::enter)
		            && input.held(&InputState::alt)));
	}

	void update_bool(InputManager const &input, bool &value, bool default_value)
	{
		if (reset_pressed(input))
			value = default_value;
		else if (input.pressed(&InputState::enter)
		    && !input.held(&InputState::mod))
			value = !value;
	}

	template<typename Set, typename Clear>
	void update(InputManager const &input, int column, CL::Option<u8> current,
	    Set set, Clear clear, int max = 255, int min = 0,
	    int vertical_step = 16)
	{
		if (!input.held(&InputState::enter)) {
			editing = false;
			return;
		}

		if (input.pressed(&InputState::enter)
		    && !input.held(&InputState::mod)) {
			editing = true;
			started_empty = current.is_none();
			if (reset_pressed(input)) {
				clear();
				editing = false;
				return;
			}

			value = current.is_some() ? *current : last[column];
			if (value < min && current.is_none())
				value = static_cast<u8>(min);
			last[column] = value;
			if (current.is_none())
				set(value);
		}

		if (!editing)
			return;

		if (reset_pressed(input)) {
			clear();
			editing = false;
			return;
		}

		int next { value };
		if (input.repeated(&InputState::left))
			--next;
		if (input.repeated(&InputState::right))
			++next;
		if (input.repeated(&InputState::up))
			next += vertical_step;
		if (input.repeated(&InputState::down))
			next -= vertical_step;
		if (next == value)
			return;

		if (next < min)
			next = min;
		if (next > max)
			next = max;
		if (next != value) {
			value = static_cast<u8>(next);
			last[column] = value;
			set(value);
		}
	}
};

struct Column {
	CL::StringView name;
	float width;
};

void draw_text(
    ScreenContext &ctx, CL::StringView text, smath::Vec2 pos, CL::Color<> color)
{
	ctx.renderer.draw_string(color, ctx.font, text, pos);
}

auto id_value(auto id) -> CL::Option<u8>
{
	return id.value == empty_value ? CL::Option<u8> { }
	                               : CL::Option<u8> { id.value };
}

struct EffectInfo {
	u8 id;
	CL::StringView short_name, name, description, parameter;
	bool phrase, table;
};

inline constexpr EffectInfo effect_info[] {
	{ effect_volume, "VOL", "Volume", "Sets the current voice's volume.",
	    "00-7F: volume", true, true },
	{ effect_hop, "HOP", "Hop",
	    "Stops the track or jumps within a table FX column.",
	    "Phrase: FF stops, table: low nibble = row", true, true },
	{ effect_tho, "THO", "Table hop",
	    "Jumps the entire instrument table to another row.",
	    "Low nibble: target row (0-F)", false, true },
	{ effect_slide, "SLD", "Note slide",
	    "Glides to a new note on the same instrument without retriggering.",
	    "Ticks to target note (00 = 6)", true, false },
	{ effect_pitch_up, "PUP", "Pitch up",
	    "Raises the current pitch smoothly over one row.",
	    "00-FF: semitones up", true, false },
	{ effect_pitch_down, "PDN", "Pitch down",
	    "Lowers the current pitch smoothly over one row.",
	    "00-FF: semitones down", true, false },
	{ effect_legato, "LEG", "Legato",
	    "Changes pitch on the same instrument without retriggering the voice.",
	    "No parameter", true, false },
	{ effect_vibrato, "VIB", "Vibrato",
	    "Oscillates the pitch around the current note.",
	    "XY: X cycles/row, Y depth in eighths of a semitone", true, false },
	{ effect_probability, "PRB", "Probability",
	    "Randomly skips the note on this row.", "00-FF: 0-100% trigger chance",
	    true, false },
	{ effect_ratchet, "RAT", "Ratchet",
	    "Retriggers the note multiple times within a row.",
	    "01-FF: triggers per row (00 = 1)", true, false },
	{ effect_groove, "GRV", "Groove",
	    "Switches the global groove starting on the next row.",
	    "00-0F: groove slot", true, false },
};

inline auto effect_status(
    Effect const &fx, Instrument const &instrument, bool table) -> CL::String
{
	int const v { fx.parameter };
	switch (fx.id) {
	case effect_volume:
		return CL::format("Volume: {}%", CL::Math::min(v, 127) * 100 / 127);
	case effect_hop:
		if (table)
			return CL::format("FX jump: row {:X}", v & 15);
		return v == 255 ? CL::String { "Stop track" }
		                : CL::String { "HOP: unused value" };
	case effect_tho:
		return CL::format("Table jump: row {:X}", v & 15);
	case effect_slide:
		return CL::format("Slide: {} ticks", v ? v : ticks_per_row);
	case effect_pitch_up:
		return CL::format("Pitch up: {} semitones", v);
	case effect_pitch_down:
		return CL::format("Pitch down: {} semitones", v);
	case effect_legato:
		return CL::String { "Legato: no parameter" };
	case effect_vibrato:
		return CL::format(
		    "Vibrato: {} cycles/row, {}/8 semitones", v >> 4, v & 15);
	case effect_probability:
		return CL::format(
		    "Trigger chance: {}%", v == 255 ? 100 : v * 100 / 256);
	case effect_groove:
		return v < ProjectData::groove_count
		    ? CL::format("Groove: {:02X}", v)
		    : CL::String { "Invalid groove slot" };
	case effect_ratchet:
		return CL::format("Ratchet: {} triggers/row", CL::Math::max(1, v));
	default:
		break;
	}
	if (fx.id >= effect_parameter_base && fx.id < effect_parameter_limit) {
		usize const index { usize(fx.id - effect_parameter_base) };
		if (index < instrument.parameters.size()) {
			auto const &def { instrument.parameters.definition(index) };
			return CL::format("{}: {}", def.name,
			    def.format(CL::Math::clamp(fx.parameter, def.min, def.max)));
		}
	}
	return CL::String { "Select effect" };
}

struct GridCell {
	ScreenContext &ctx;
	smath::Vec2 pos;
	bool selected { };
	CL::Option<CL::Color<>> foreground { };

	void text(CL::StringView value, bool muted = false) const
	{
		if (selected)
			ctx.draw_cursor(pos, ctx.renderer.measure_string(value));
		auto color { foreground ? *foreground : ctx.palette.foreground };
		if (muted)
			color = ctx.palette.muted;
		draw_text(ctx, value, pos, color);
	}

	void byte(CL::Option<u8> value, bool muted = false) const
	{
		char const label[] {
			value.is_some() ? hex_digits[*value >> 4] : '-',
			value.is_some() ? hex_digits[*value & 0xf] : '-',
		};
		text(CL::StringView(label, sizeof(label)), muted || value.is_none());
	}

	void note(CL::Option<u8> value) const
	{
		if (value.is_some() && *value == note_off) {
			text("OFF");
			return;
		}

		if (value.is_none() || *value > 127) {
			text("---", true);
			return;
		}

		static constexpr char names[] { "CCDDEFFGGAAB" };
		static constexpr char accidentals[] { "-#-#--#-#-#-" };
		auto const pitch { *value % 12 };
		auto const octave { *value / 12 - 1 };
		char const label[] {
			names[pitch],
			accidentals[pitch],
			octave < 0 ? '-' : static_cast<char>('0' + octave),
			'1',
		};
		text(CL::StringView(label, octave < 0 ? 4 : 3));
	}

	void effect_name(Effect const &effect) const
	{
		if (effect.id == empty_value)
			text("---", true);
		else {
			for (auto const &info : effect_info)
				if (info.id == effect.id) {
					text(info.short_name);
					return;
				}
			byte(effect.id);
		}
	}

private:
	static constexpr char hex_digits[] { "0123456789ABCDEF" };
};

struct EffectPicker {
	bool active { }, armed { }, wait_release { }, pending { };
	int selected { }, count { }, scroll { };
	static constexpr int columns { 8 }, visible_rows { 12 };
	u8 ids[256] { };

	auto update(ScreenContext &ctx, Effect &effect, GridEditor &editor,
	    int column, Instrument const &instrument, bool table) -> bool
	{
		auto const &input { ctx.input };
		if (wait_release) {
			if (!input.held(&InputState::enter)
			    && !input.held(&InputState::alt))
				wait_release = false;

			return false;
		}

		if (!active) {
			if (GridEditor::reset_pressed(input)
			    && !input.held(&InputState::mod)) {
				effect = { };
				pending = false;
				return false;
			}

			if (input.pressed(&InputState::enter)
			    && !input.held(&InputState::mod)
			    && !input.held(&InputState::alt)) {
				pending = true;
			}

			if (input.released(&InputState::enter)) {
				if (pending && effect.id == empty_value)
					effect.id = editor.last[column];

				pending = false;
			}

			if (!pending || !input.held(&InputState::enter)
			    || input.held(&InputState::mod) || input.held(&InputState::alt)
			    || !input.pressed(&InputState::up)) {
				return false;
			}

			pending = false;
			count = 0;

			for (auto const &info : effect_info)
				if (table ? info.table : info.phrase)
					ids[count++] = info.id;

			auto const type { ctx.data.instrument_types[instrument.type] };

			if (type.parameter_effects) {
				for (usize i { }; i < instrument.parameters.size()
				    && i < effect_parameter_limit - effect_parameter_base;
				    ++i) {
					ids[count++] = static_cast<u8>(effect_parameter_base + i);
				}
			}

			selected = scroll = 0;
			for (int i { }; i < count; ++i)
				if (ids[i] == effect.id)
					selected = i;
			active = true;
			armed = false;
			editor.editing = false;
		} else {
			if (!input.held(&InputState::enter))
				armed = true;

			if (input.pressed(&InputState::alt)
			    || (armed && input.pressed(&InputState::enter))) {
				if (!input.pressed(&InputState::alt)) {
					effect.id = ids[selected];
					editor.last[column] = effect.id;
				}
				active = false;
				wait_release = true;
				return false;
			}

			if (armed) {
				int const previous { selected };

				if (input.repeated(&InputState::left) && selected % columns > 0)
					--selected;
				if (input.repeated(&InputState::right)
				    && selected % columns < columns - 1 && selected + 1 < count)
					++selected;
				if (input.repeated(&InputState::up) && selected >= columns)
					selected -= columns;
				if (input.repeated(&InputState::down)
				    && selected + columns < count)
					selected += columns;

				if (selected != previous)
					input.mark_navigation_moved();
			}
		}

		ctx.data.screen_chrome_hidden = true;
		draw_text(ctx, "Select effect", { 16, 16 }, ctx.palette.foreground);

		int const row { selected / columns };
		if (row < scroll)
			scroll = row;
		if (row >= scroll + visible_rows)
			scroll = row - visible_rows + 1;

		int const first { scroll * columns };
		for (int i { first }; i < count && i < first + columns * visible_rows;
		    ++i) {
			auto const id { ids[i] };
			CL::StringView label;

			for (auto const &info : effect_info)
				if (info.id == id)
					label = info.short_name;

			if (id >= effect_parameter_base)
				label = instrument.parameters
				            .definition(id - effect_parameter_base)
				            .short_name.view();

			GridCell {
				ctx,
				{ 16.f + float(i % columns) * 40.f,
				    44.f + float(i / columns - scroll) * 12.f },
				i == selected,
			}
			    .text(label);
		}

		auto const id { ids[selected] };
		auto details = [&](CL::StringView name, CL::StringView description,
		                   CL::StringView parameter) {
			constexpr int width { SCREEN_W - 32 };
			float y { 192.f };
			y += ctx.renderer.draw_wrapped_string(
			         ctx.palette.foreground, ctx.font, name, { 16.f, y }, width)
			    + 4.f;
			y += ctx.renderer.draw_wrapped_string(ctx.palette.foreground,
			         ctx.font, description, { 16.f, y }, width)
			    + 4.f;
			ctx.renderer.draw_wrapped_string(
			    ctx.palette.muted, ctx.font, parameter, { 16.f, y }, width);
		};
		for (auto const &info : effect_info)
			if (info.id == id)
				details(info.name, info.description, info.parameter);
		if (id >= effect_parameter_base) {
			auto const &def { instrument.parameters.definition(
				id - effect_parameter_base) };
			details(def.name, "Sets this instrument parameter during playback.",
			    CL::format("Range: {:02X}-{:02X}", def.min, def.max).view());
		}
		return true;
	}
};

template<unsigned N>
void draw_grid(ScreenContext &ctx, Cursor &cursor, Column const (&columns)[N],
    int rows, auto draw_cell, int first_row = 0, bool phrase_rows = false,
    bool update_cursor = true, bool rate_row = false,
    GridSelection const *selection = nullptr)
{
	auto const foreground { ctx.palette.foreground };

	auto const heading_color { ctx.palette.muted };

	auto const cursor_color { ctx.palette.accent };

	auto const secondary_color { ctx.palette.secondary };
	SelectionOutline outline;
	bool const selecting { selection
		&& selection->mode != SelectionMode::None };

	if (update_cursor)
		cursor.update(ctx.input, rows, N);

	float x { 48 };

	for (auto const &column : columns) {
		draw_text(ctx, column.name, { x, 32 }, heading_color);
		x += column.width;
	}

	for (int row { }; row < rows; ++row) {
		float const y { 48.f + 12.f * row };
		auto row_color { foreground };
		if (cursor.row == row)
			row_color = cursor_color;
		else if (phrase_rows && (first_row + row) % 4 == 0)
			row_color = secondary_color;
		if (rate_row && row == 16)
			draw_text(ctx, "RT", { 16, y }, row_color);
		else
			GridCell {
				ctx, { 16, y }, false, CL::Option<CL::Color<>> { row_color }
			}.byte(static_cast<u8>(first_row + row));
		x = 48;

		for (unsigned column { }; column < N; ++column) {
			if (selection && selection->contains(row, column, cursor))
				outline.include(
				    { x - 2, y - 2 }, { columns[column].width - 2, 12 });
			bool const selected {
				!selecting && cursor.row == row
				    && cursor.column == static_cast<int>(column),
			};
			draw_cell(row, column, GridCell { ctx, { x, y }, selected });
			x += columns[column].width;
		}
	}
	outline.draw(ctx);
	if (selection && selection->mode != SelectionMode::None)
		ctx.data.status_hint = CL::format("Selection: {}", selection->name());
}

export enum class FieldAlignment { Left, Right };
export struct Field {
	FieldAlignment alignment { FieldAlignment::Right };
	// The callback receives the current value's formatted representation.
	CL::Function<CL::String(CL::StringView) const> hint;

	void update_hint(
	    ScreenContext &ctx, bool selected, CL::StringView value) const
	{
		if (selected && hint)
			ctx.data.status_hint = hint(value);
	}
};

export struct ByteField : Field {
	float value_gap { 4 };
	CL::Function<CL::String(u8) const> formatter;
	static void update(GridEditor &editor, InputManager const &input, u8 &value,
	    u8 default_value, int min, int max)
	{
		editor.update(
		    input, 0, value, [&](u8 v) { value = v; },
		    [&] { value = default_value; }, max, min);
	}

	void draw(
	    ScreenContext &ctx, smath::Vec2 anchor, u8 value, bool selected) const
	{
		auto const muted { ctx.palette.muted };
		auto const hex { CL::format("{:02X}", value) };
		auto const formatted {
			formatter ? formatter(value) : CL::format("{}", value),
		};
		float const width { ctx.renderer.measure_string(hex.view()).x() };
		float const x {
			alignment == FieldAlignment::Right ? anchor.x() - width
			                                   : anchor.x(),
		};
		GridCell { ctx, { x, anchor.y() }, selected }.text(hex.view());
		float const hint_x {
			alignment == FieldAlignment::Right ? x - value_gap
			        - ctx.renderer.measure_string(formatted.view()).x()
			                                   : x + width + value_gap,
		};
		draw_text(ctx, formatted.view(), { hint_x, anchor.y() }, muted);
		update_hint(ctx, selected, formatted.view());
	}
};

export struct ColorField : Field {
	static void update(GridEditor &editor, InputManager const &input,
	    CL::Color<> &value, CL::Color<> default_value, int component)
	{
		auto channels { value.as_rgba8() };
		auto const defaults { default_value.as_rgba8() };
		auto set {
			[&](u8 v) {
			    channels[component] = v;
			    value = CL::Color<>(
			        channels[0], channels[1], channels[2], channels[3]);
			},
		};
		editor.update(input, component, channels[component], set,
		    [&] { set(defaults[component]); });
	}

	void draw(ScreenContext &ctx, smath::Vec2 anchor, CL::Color<> value,
	    bool selected, int component) const
	{
		auto const bg { ctx.palette.background };
		auto channels { value.as_rgba8() };
		float const x {
			alignment == FieldAlignment::Right ? anchor.x() - 48.f : anchor.x(),
		};

		for (int n { 0 }; n < 3; ++n) {
			auto const hex { CL::format("{:02X}", channels[n]) };
			GridCell { ctx, { x + n * 16.f, anchor.y() },
				selected && component == n }
			    .text(hex.view());
		}

		float const swatch { alignment == FieldAlignment::Right ? x - 8
			                                                    : x + 48 };
		ctx.renderer.draw_rectangle(value, { swatch, anchor.y() }, { 8, 8 });
		ctx.renderer.draw_rectangle_outline(bg.brightness() > 0.5f
		        ? CL::Color<>::black()
		        : CL::Color<>::white(),
		    { swatch, anchor.y() }, { 8, 8 });
		auto const text {
			CL::format(
			    "#{:02X}{:02X}{:02X}", channels[0], channels[1], channels[2]),
		};
		update_hint(ctx, selected, text.view());
	}
};

export struct BoolField : Field {
	static void update(GridEditor &editor, InputManager const &input,
	    bool &value, bool default_value)
	{
		editor.update_bool(input, value, default_value);
	}

	void draw(
	    ScreenContext &ctx, smath::Vec2 anchor, bool value, bool selected) const
	{
		CL::StringView const text { value ? "ON" : "OFF" };
		float const x {
			alignment == FieldAlignment::Right
			    ? anchor.x() - ctx.renderer.measure_string(text).x()
			    : anchor.x(),
		};
		GridCell { ctx, { x, anchor.y() }, selected }.text(text);
		update_hint(ctx, selected, text);
	}
};

struct ConfigField {
	GridEditor editor;
	ByteField byte_field;
	ColorField color_field;
	BoolField bool_field;

	bool update(InputManager const &input, ConfigValue &entry, int component)
	{
		if (auto byte { entry.value.get<u8>() }; byte) {
			auto const before { *byte };
			byte_field.update(editor, input, *byte,
			    *entry.default_value.get<u8>(), entry.min, entry.max);
			return before != *byte;
		}
		if (auto color { entry.value.get<CL::Color<>>() }; color) {
			auto const before { *color };
			color_field.update(editor, input, *color,
			    *entry.default_value.get<CL::Color<>>(), component);
			return before != *color;
		}
		if (auto flag { entry.value.get<bool>() }; flag) {
			auto const before { *flag };
			bool_field.update(
			    editor, input, *flag, *entry.default_value.get<bool>());
			return before != *flag;
		}
		return false;
	}

	void draw(ScreenContext &ctx, ConfigValue const &entry, CL::StringView name,
	    float y, bool active, int component)
	{
		auto hint {
			[label = CL::String(name)](CL::StringView value) {
			    return CL::format("{}: {}", label, value);
			},
		};
		byte_field.hint = CL::Function<CL::String(CL::StringView) const>(hint);
		color_field.hint = CL::Function<CL::String(CL::StringView) const>(hint);
		bool_field.hint = CL::Function<CL::String(CL::StringView) const>(hint);
		smath::Vec2 const right { 304, y };
		if (auto byte { entry.value.get<u8>() }; byte)
			byte_field.draw(ctx, right, *byte, active);
		else if (auto color { entry.value.get<CL::Color<>>() }; color)
			color_field.draw(ctx, right, *color, active, component);
		else if (auto flag { entry.value.get<bool>() }; flag)
			bool_field.draw(ctx, right, *flag, active);
	}
};
}

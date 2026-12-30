module;

#include <chrono>

export module HexKit:TrackerScreens;

import CommonLib;
import smath;

import :AppData;
import :Backend;
import :Config;
import :Font;
import :InputManager;
import :Renderer;
import :Screen;

namespace HexKit {

struct Cursor {
	int row { };
	int column { };

	void update(InputManager const &input, int rows, int columns)
	{
		if (input.held(&InputState::mod) || input.held(&InputState::enter))
			return;

		if (input.repeated(&InputState::up) && row > 0)
			--row;
		if (input.repeated(&InputState::down) && row + 1 < rows)
			++row;
		if (input.repeated(&InputState::left) && column > 0)
			--column;
		if (input.repeated(&InputState::right) && column + 1 < columns)
			++column;
	}
};

struct EmptyCellTap {
	std::chrono::steady_clock::time_point last { };
	int row { -1 }, column { -1 };
	bool was_empty { };

	auto update(InputManager const &input, Cursor const &cursor, bool empty)
	    -> bool
	{
		if (!input.pressed(&InputState::enter) || input.held(&InputState::mod))
			return false;
		auto const now { std::chrono::steady_clock::now() };
		bool const twice { was_empty && row == cursor.row
			&& column == cursor.column
			&& now - last < std::chrono::milliseconds(400) };
		last = now;
		row = cursor.row;
		column = cursor.column;
		was_empty = empty && !twice;
		return twice;
	}
};

auto chain_empty(AppData::Chain const &chain) -> bool
{
	for (int row = 0; row < AppData::pattern_rows; ++row) {
		auto const &step { chain[row] };
		if (step.phrase.value != empty_value || step.transpose != 0)
			return false;
	}
	return true;
}

auto phrase_empty(AppData::Phrase const &phrase) -> bool
{
	for (int row = 0; row < AppData::pattern_rows; ++row) {
		auto const &step { phrase[row] };
		if (step.note != empty_value || step.velocity != empty_value
		    || step.instrument.value != empty_value)
			return false;
		for (int i = 0; i < 3; ++i)
			if (step.effects[i].id != empty_value)
				return false;
	}
	return true;
}

auto unused_chain(AppData const &data, int skip_row, int skip_column)
    -> CL::Option<u8>
{
	bool used[256] { };
	for (int row = 0; row < AppData::song_rows; ++row)
		for (int column = 0; column < AppData::tracks; ++column)
			if ((row != skip_row || column != skip_column)
			    && data.song[row][column].value != empty_value)
				used[data.song[row][column].value] = true;
	for (int id = 0; id < 255; ++id)
		if (!used[id] && chain_empty(data.chains[id]))
			return static_cast<u8>(id);
	return { };
}

auto unused_phrase(AppData const &data, int chain_id, int skip_row)
    -> CL::Option<u8>
{
	bool used[256] { };
	for (int id = 0; id < 256; ++id)
		for (int row = 0; row < AppData::pattern_rows; ++row)
			if ((id != chain_id || row != skip_row)
			    && data.chains[id][row].phrase.value != empty_value)
				used[data.chains[id][row].phrase.value] = true;
	for (int id = 0; id < 255; ++id)
		if (!used[id] && phrase_empty(data.phrases[id]))
			return static_cast<u8>(id);
	return { };
}

// A separate remembered value for each column keeps unrelated fields
// independent.
struct GridEditor {
	u8 last[9] { };
	u8 value { };
	bool editing { };
	bool started_empty { };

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
			if (input.held(&InputState::alt)) {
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
		if (input.pressed(&InputState::alt)) {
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

constexpr Column song_columns[] {
	{ "1", 32 },
	{ "2", 32 },
	{ "3", 32 },
	{ "4", 32 },
	{ "5", 32 },
	{ "6", 32 },
	{ "7", 32 },
	{ "8", 32 },
};
constexpr Column chain_columns[] { { "PHRASE", 64 }, { "TRANSPOSE", 80 } };
constexpr Column phrase_columns[] {
	{ "NOTE", 40 },
	{ "VEL", 32 },
	{ "INST", 40 },
	{ "FX1", 24 },
	{ "", 24 },
	{ "FX2", 24 },
	{ "", 24 },
	{ "FX3", 24 },
	{ "", 24 },
};
constexpr Column table_columns[] {
	{ "NOTE", 40 },
	{ "VEL", 32 },
	{ "FX1", 24 },
	{ "", 24 },
	{ "FX2", 24 },
	{ "", 24 },
	{ "FX3", 24 },
	{ "", 24 },
};
constexpr Column instrument_columns[] { { "TABLE", 64 } };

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

struct GridCell {
	ScreenContext &ctx;
	smath::Vec2 pos;
	CL::Color<> foreground;
	CL::Color<> cursor_color;
	bool selected { };

	void text(CL::StringView value, bool muted = false) const
	{
		if (selected) {
			auto const size { ctx.renderer.measure_string(value) };
			float const left { pos.x() - 2 }, right { pos.x() + size.x() };
			float const top { pos.y() - 2 }, bottom { pos.y() + size.y() };
			ctx.renderer.draw_rectangle(cursor_color, { left, top }, { 2, 1 });
			ctx.renderer.draw_rectangle(
			    cursor_color, { left, top + 1 }, { 1, 1 });
			ctx.renderer.draw_rectangle(cursor_color, { right, top }, { 2, 1 });
			ctx.renderer.draw_rectangle(
			    cursor_color, { right + 1, top + 1 }, { 1, 1 });
			ctx.renderer.draw_rectangle(
			    cursor_color, { left, bottom + 1 }, { 2, 1 });
			ctx.renderer.draw_rectangle(
			    cursor_color, { left, bottom }, { 1, 1 });
			ctx.renderer.draw_rectangle(
			    cursor_color, { right, bottom + 1 }, { 2, 1 });
			ctx.renderer.draw_rectangle(
			    cursor_color, { right + 1, bottom }, { 1, 1 });
		}

		draw_text(ctx, value, pos,
		    muted ? ctx.config.get_color(InterfaceConfig::muted_foreground)
		                .unwrap()
		          : foreground);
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
		else if (effect.id == 0)
			text("VOL");
		else
			byte(effect.id);
	}

private:
	static constexpr char hex_digits[] { "0123456789ABCDEF" };
};

template<unsigned N>
void draw_grid(ScreenContext &ctx, Cursor &cursor, Column const (&columns)[N],
    int rows, auto draw_cell, int first_row = 0, bool phrase_rows = false)
{
	auto const foreground {
		ctx.config.get_color(InterfaceConfig::foreground).unwrap()
	};
	auto const heading_color {
		ctx.config.get_color(InterfaceConfig::muted_foreground).unwrap()
	};
	auto const cursor_color {
		ctx.config.get_color(InterfaceConfig::primary_accent).unwrap()
	};
	auto const secondary_color {
		ctx.config.get_color(InterfaceConfig::secondary_accent).unwrap()
	};

	cursor.update(ctx.input, rows, N);

	float x { 48 };
	for (auto const &column : columns) {
		draw_text(ctx, column.name, { x, 32 }, heading_color);
		x += column.width;
	}

	for (int row { }; row < rows; ++row) {
		float const y { 48.f + 12.f * row };
		auto const row_color { cursor.row == row            ? cursor_color
			    : phrase_rows && (first_row + row) % 4 == 0 ? secondary_color
			                                                : foreground };
		GridCell { ctx, { 16, y }, row_color, cursor_color }.byte(
		    static_cast<u8>(first_row + row));
		x = 48;
		for (unsigned column { }; column < N; ++column) {
			bool const selected { cursor.row == row
				&& cursor.column == static_cast<int>(column) };
			draw_cell(row, column,
			    GridCell { ctx, { x, y }, foreground, cursor_color, selected });
			x += columns[column].width;
		}
	}
}

export struct SongScreen final : Screen {
	auto name() const -> CL::StringView override { return "Song"; }
	auto shorthand() const -> char override { return 'S'; }

	auto selected_chain(AppData const &data) const -> CL::Option<ChainId>
	{
		auto id { data.song[m_cursor.row][m_cursor.column] };
		return id.value == empty_value ? CL::Option<ChainId> { }
		                               : CL::Option<ChainId> { id };
	}

	void tick(ScreenContext &ctx) override
	{
		auto &cell { ctx.data.song[m_cursor.row][m_cursor.column] };
		if (m_tap.update(ctx.input, m_cursor, cell.value == empty_value)) {
			if (auto id = unused_chain(ctx.data, m_cursor.row, m_cursor.column);
			    id.is_some())
				cell = ChainId { *id };
		}
		m_editor.update(
		    ctx.input, m_cursor.column, id_value(cell),
		    [&](u8 value) { cell = ChainId { value }; }, [&] { cell = { }; },
		    254);
		draw_grid(ctx, m_cursor, song_columns, AppData::song_rows,
		    [&](int row, int column, GridCell cell) {
			    auto const id { ctx.data.song[row][column] };
			    cell.byte(id_value(id),
			        id.value != empty_value
			            && chain_empty(ctx.data.chains[id.value]));
		    });
	}

private:
	Cursor m_cursor;
	GridEditor m_editor;
	EmptyCellTap m_tap;
};

export struct ChainScreen final : Screen {
	using EnterArg = ChainId;

	auto name() const -> CL::StringView override { return "Chain"; }
	auto shorthand() const -> char override { return 'C'; }
	auto identifier() const -> CL::Option<u8> override { return m_id.value; }

	void enter(ChainId id)
	{
		m_id = id;
		m_cursor = { };
	}

	auto selected_phrase(AppData const &data) const -> CL::Option<PhraseId>
	{
		auto id { data.chains[m_id.value][m_cursor.row].phrase };
		return id.value == empty_value ? CL::Option<PhraseId> { }
		                               : CL::Option<PhraseId> { id };
	}

	void tick(ScreenContext &ctx) override
	{
		auto &chain { ctx.data.chains[m_id.value] };
		auto &step { chain[m_cursor.row] };
		if (m_cursor.column == 0
		    && m_tap.update(
		        ctx.input, m_cursor, step.phrase.value == empty_value)) {
			if (auto id = unused_phrase(ctx.data, m_id.value, m_cursor.row);
			    id.is_some())
				step.phrase = PhraseId { *id };
		}
		m_editor.update(
		    ctx.input, m_cursor.column,
		    m_cursor.column == 0 ? id_value(step.phrase)
		                         : CL::Option<u8> { step.transpose },
		    [&](u8 value) {
			    if (m_cursor.column == 0)
				    step.phrase = PhraseId { value };
			    else
				    step.transpose = value;
		    },
		    [&] {
			    if (m_cursor.column == 0)
				    step.phrase = { };
			    else
				    step.transpose = ChainStep { }.transpose;
		    },
		    m_cursor.column == 0 ? 254 : 255);
		draw_grid(ctx, m_cursor, chain_columns, AppData::pattern_rows,
		    [&](int row, int column, GridCell cell) {
			    auto const &step { chain[row] };
			    cell.byte(column == 0 ? id_value(step.phrase)
			                          : CL::Option<u8> { step.transpose },
			        column == 0 && step.phrase.value != empty_value
			            && phrase_empty(ctx.data.phrases[step.phrase.value]));
		    });
	}

private:
	ChainId m_id;
	Cursor m_cursor;
	GridEditor m_editor;
	EmptyCellTap m_tap;
};

export struct PhraseScreen final : Screen {
	using EnterArg = PhraseId;

	auto name() const -> CL::StringView override { return "Phrase"; }
	auto shorthand() const -> char override { return 'P'; }
	auto identifier() const -> CL::Option<u8> override { return m_id.value; }

	void enter(PhraseId id)
	{
		m_id = id;
		m_cursor = { };
	}

	auto selected_instrument(AppData const &data) const
	    -> CL::Option<InstrumentId>
	{
		auto id { data.phrases[m_id.value][m_cursor.row].instrument };
		return id.value == empty_value ? CL::Option<InstrumentId> { }
		                               : CL::Option<InstrumentId> { id };
	}

	auto selected_note(AppData const &data) const -> CL::Option<u8> override
	{
		auto const &phrase { data.phrases[m_id.value] };
		for (int row = m_cursor.row; row >= 0; --row) {
			auto const note { phrase[row].note };
			if (note != empty_value)
				return note <= 127 ? CL::Option<u8> { note }
				                   : CL::Option<u8> { };
		}
		return { };
	}

	void tick(ScreenContext &ctx) override
	{
		auto &phrase { ctx.data.phrases[m_id.value] };
		auto &step { phrase[m_cursor.row] };
		int const column { m_cursor.column };
		{
			CL::Option<u8> current;
			if (column == 0)
				current = step.note == empty_value
				    ? CL::Option<u8> { }
				    : CL::Option<u8> { step.note };
			else if (column == 1)
				current = step.velocity == empty_value
				    ? CL::Option<u8> { }
				    : CL::Option<u8> { step.velocity };
			else if (column == 2)
				current = id_value(step.instrument);
			else {
				auto const &effect { step.effects[(column - 3) / 2] };
				if (effect.id != empty_value)
					current
					    = (column - 3) % 2 == 0 ? effect.id : effect.parameter;
			}
			m_editor.update(
			    ctx.input, column, current,
			    [&](u8 value) {
				    switch (column) {
				    case 0:
					    step.note = value;
					    if (step.velocity == empty_value)
						    step.velocity = m_editor.last[1];
					    if (step.instrument.value == empty_value)
						    step.instrument = InstrumentId { m_editor.last[2] };
					    break;
				    case 1:
					    step.velocity = value;
					    break;
				    case 2:
					    step.instrument = InstrumentId { value };
					    break;
				    default: {
					    auto &effect { step.effects[(column - 3) / 2] };
					    if ((column - 3) % 2 == 0)
						    effect.id = value;
					    else if (effect.id != empty_value)
						    effect.parameter = value;
					    break;
				    }
				    }
			    },
			    [&] {
				    switch (column) {
				    case 0:
					    if (m_editor.started_empty) {
						    step.note = note_off;
						    step.velocity = empty_value;
						    step.instrument = { };
						    break;
					    }
					    [[fallthrough]];
				    case 1:
				    case 2:
					    step.note = empty_value;
					    step.velocity = empty_value;
					    step.instrument = { };
					    break;
				    default: {
					    auto &effect { step.effects[(column - 3) / 2] };
					    if ((column - 3) % 2 == 0)
						    effect = { };
					    else if (effect.id != empty_value)
						    effect.parameter = 0;
					    break;
				    }
				    }
			    },
			    column == 0
			        ? 127
			        : (column >= 3 && (column - 3) % 2 == 1 ? 255 : 254),
			    column == 0 ? 12 : 0, column == 0 ? 12 : 16);
		}
		draw_grid(
		    ctx, m_cursor, phrase_columns, AppData::pattern_rows,
		    [&](int row, int column, GridCell cell) {
			    auto const &step { phrase[row] };
			    switch (column) {
			    case 0:
				    cell.note(step.note == empty_value
				            ? CL::Option<u8> { }
				            : CL::Option<u8> { step.note });
				    break;
			    case 1:
				    cell.byte(step.velocity == empty_value
				            ? CL::Option<u8> { }
				            : CL::Option<u8> { step.velocity });
				    break;
			    case 2:
				    cell.byte(id_value(step.instrument));
				    break;
			    default: {
				    auto const field { column - 3 };
				    auto const &effect { step.effects[field / 2] };
				    if (field % 2 == 0)
					    cell.effect_name(effect);
				    else
					    cell.byte(effect.id != empty_value ? effect.parameter
					                                       : u8 { 0 });
				    break;
			    }
			    }
		    },
		    0, true);
	}

private:
	PhraseId m_id;
	Cursor m_cursor;
	GridEditor m_editor { .last = { 60 } };
};

struct TableSelection {
	TableId table;
	InstrumentId instrument;
};

export struct InstrumentScreen final : Screen {
	using EnterArg = InstrumentId;

	auto name() const -> CL::StringView override { return "Instrument"; }
	auto shorthand() const -> char override { return 'I'; }
	auto identifier() const -> CL::Option<u8> override { return m_id.value; }
	void enter(InstrumentId id) { m_id = id; }

	auto selected_table(AppData const &data) const -> CL::Option<TableId>
	{
		auto id { data.instruments[m_id.value].table };
		return id.value == empty_value ? CL::Option<TableId> { }
		                               : CL::Option<TableId> { id };
	}

	auto selected_instrument(AppData const &) const -> CL::Option<InstrumentId>
	{
		return m_id;
	}
	auto selected_table_page(AppData const &data) const
	    -> CL::Option<TableSelection>
	{
		auto table { selected_table(data) };
		if (table.is_none())
			return { };
		return TableSelection { *table, m_id };
	}
	void tick(ScreenContext &ctx) override
	{
		auto &table { ctx.data.instruments[m_id.value].table };
		m_editor.update(
		    ctx.input, 0, id_value(table),
		    [&](u8 value) { table = TableId { value }; }, [&] { table = { }; },
		    254);
		draw_grid(ctx, m_cursor, instrument_columns, 1,
		    [&](int, int, GridCell cell) { cell.byte(id_value(table)); });
	}

private:
	InstrumentId m_id;
	Cursor m_cursor;
	GridEditor m_editor;
};

export struct TableScreen final : Screen {
	using EnterArg = TableSelection;
	auto name() const -> CL::StringView override { return "Table"; }
	auto shorthand() const -> char override { return 'T'; }
	auto identifier() const -> CL::Option<u8> override
	{
		return m_selection.table.value;
	}
	void enter(TableSelection selection)
	{
		m_selection = selection;
		m_cursor = { };
	}
	auto selected_instrument(AppData const &) const -> CL::Option<InstrumentId>
	{
		return m_selection.instrument;
	}
	void tick(ScreenContext &ctx) override
	{
		auto &table { ctx.data.tables[m_selection.table.value] };
		auto &step { table[m_cursor.row] };
		int const column { m_cursor.column };
		CL::Option<u8> current;
		if (column == 0)
			current = step.note == empty_value ? CL::Option<u8> { }
			                                   : CL::Option<u8> { step.note };
		else if (column == 1)
			current = step.velocity == empty_value
			    ? CL::Option<u8> { }
			    : CL::Option<u8> { step.velocity };
		else {
			auto const &effect { step.effects[(column - 2) / 2] };
			if (effect.id != empty_value)
				current = (column - 2) % 2 == 0 ? effect.id : effect.parameter;
		}
		m_editor.update(
		    ctx.input, column, current,
		    [&](u8 value) {
			    if (column == 0)
				    step.note = value;
			    else if (column == 1)
				    step.velocity = value;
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
				    step.note = m_editor.started_empty ? note_off : empty_value;
			    else if (column == 1)
				    step.velocity = empty_value;
			    else {
				    auto &effect { step.effects[(column - 2) / 2] };
				    if ((column - 2) % 2 == 0)
					    effect = { };
				    else if (effect.id != empty_value)
					    effect.parameter = 0;
			    }
		    },
		    column == 0 ? 127
		                : (column >= 2 && (column - 2) % 2 == 1 ? 255 : 254));
		draw_grid(
		    ctx, m_cursor, table_columns, AppData::pattern_rows,
		    [&](int row, int col, GridCell cell) {
			    auto const &item { table[row] };
			    if (col == 0) {
				    if (item.note == note_off)
					    cell.text("OFF");
				    else
					    cell.byte(item.note == empty_value
					            ? CL::Option<u8> { }
					            : CL::Option<u8> { item.note });
			    } else if (col == 1)
				    cell.byte(item.velocity == empty_value
				            ? CL::Option<u8> { }
				            : CL::Option<u8> { item.velocity });
			    else {
				    auto const &effect { item.effects[(col - 2) / 2] };
				    if ((col - 2) % 2 == 0)
					    cell.effect_name(effect);
				    else
					    cell.byte(effect.id != empty_value ? effect.parameter
					                                       : u8 { 0 });
			    }
		    },
		    0, true);
	}

private:
	TableSelection m_selection;
	Cursor m_cursor;
	GridEditor m_editor;
};

export struct InstrumentModsScreen final : Screen {
	using EnterArg = InstrumentId;

	auto name() const -> CL::StringView override { return "Instrument Mods"; }
	auto shorthand() const -> char override { return 'M'; }
	auto identifier() const -> CL::Option<u8> override { return m_id.value; }
	void enter(InstrumentId id) { m_id = id; }

private:
	InstrumentId m_id;
};

export struct InstrumentPoolScreen final : Screen {
	auto name() const -> CL::StringView override { return "Instrument Pool"; }
	auto shorthand() const -> char override { return 'U'; }
};

export struct SettingsScreen final : Screen {
	auto name() const -> CL::StringView override { return "Settings"; }
	auto shorthand() const -> char override { return 'F'; }
};

export struct ProjectScreen final : Screen {
	auto name() const -> CL::StringView override { return "Project"; }
	auto shorthand() const -> char override { return 'J'; }
};

export struct ScaleScreen final : Screen {
	auto name() const -> CL::StringView override { return "Scale"; }
	auto shorthand() const -> char override { return 'K'; }
};

export struct MixerScreen final : Screen {
	auto name() const -> CL::StringView override { return "Mixer"; }
	auto shorthand() const -> char override { return 'V'; }
};

}

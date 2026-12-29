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
		if (input.held(&InputState::mod))
			return;

		if (input.pressed(&InputState::up) && row > 0)
			--row;
		if (input.pressed(&InputState::down) && row + 1 < rows)
			++row;
		if (input.pressed(&InputState::left) && column > 0)
			--column;
		if (input.pressed(&InputState::right) && column + 1 < columns)
			++column;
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

void draw_text(
    ScreenContext &ctx, CL::StringView text, smath::Vec2 pos, CL::Color<> color)
{
	ctx.renderer.draw_string(color, ctx.font, text, pos);
}

auto id_value(auto id) -> CL::Option<u8>
{
	return id.map([](auto value) { return value.value; });
}

struct GridCell {
	ScreenContext &ctx;
	smath::Vec2 pos;
	CL::Color<> foreground;
	CL::Color<> cursor_color;
	bool selected { };

	void text(CL::StringView value) const
	{
		if (selected)
			ctx.renderer.draw_rectangle(
			    cursor_color, pos, ctx.renderer.measure_string(value));

		draw_text(ctx, value, pos, foreground);
	}

	void byte(CL::Option<u8> value) const
	{
		char const label[] {
			value.is_some() ? hex_digits[*value >> 4] : '-',
			value.is_some() ? hex_digits[*value & 0xf] : '-',
		};
		text(CL::StringView(label, sizeof(label)));
	}

	void note(CL::Option<u8> value) const
	{
		if (value.is_none() || *value > 127) {
			text("---");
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

	void effect_name(CL::Option<Effect> const &effect) const
	{
		if (effect.is_some()) {
			auto const &name { effect->name };
			text(CL::StringView(name.data(), name.size()));
		} else {
			text("---");
		}
	}

private:
	static constexpr char hex_digits[] { "0123456789ABCDEF" };
};

template<unsigned N>
void draw_grid(ScreenContext &ctx, Cursor &cursor, Column const (&columns)[N],
    int rows, auto draw_cell, int first_row = 0)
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

	cursor.update(ctx.input, rows, N);
	draw_text(ctx, "ROW", { 16, 32 }, heading_color);

	float x { 48 };
	for (auto const &column : columns) {
		draw_text(ctx, column.name, { x, 32 }, heading_color);
		x += column.width;
	}

	for (int row { }; row < rows; ++row) {
		float const y { 48.f + 12.f * row };
		GridCell { ctx, { 16, y }, foreground, cursor_color }.byte(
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
		return data.song[m_cursor.row][m_cursor.column];
	}

	void tick(ScreenContext &ctx) override
	{
		draw_grid(ctx, m_cursor, song_columns, AppData::song_rows,
		    [&](int row, int column, GridCell cell) {
			    cell.byte(id_value(ctx.data.song[row][column]));
		    });
	}

private:
	Cursor m_cursor;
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
		return data.chains[m_id.value][m_cursor.row].phrase;
	}

	void tick(ScreenContext &ctx) override
	{
		auto const &chain { ctx.data.chains[m_id.value] };
		draw_grid(ctx, m_cursor, chain_columns, AppData::pattern_rows,
		    [&](int row, int column, GridCell cell) {
			    auto const &step { chain[row] };
			    cell.byte(column == 0 ? id_value(step.phrase)
			                          : CL::Option<u8> { step.transpose });
		    });
	}

private:
	ChainId m_id;
	Cursor m_cursor;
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
		return data.phrases[m_id.value][m_cursor.row].instrument;
	}

	void tick(ScreenContext &ctx) override
	{
		auto const &phrase { ctx.data.phrases[m_id.value] };
		draw_grid(ctx, m_cursor, phrase_columns, AppData::pattern_rows,
		    [&](int row, int column, GridCell cell) {
			    auto const &step { phrase[row] };
			    switch (column) {
			    case 0:
				    cell.note(step.note);
				    break;
			    case 1:
				    cell.byte(step.velocity);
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
					    cell.byte(
					        effect.is_some() ? effect->parameter : u8 { 0 });
				    break;
			    }
			    }
		    });
	}

private:
	PhraseId m_id;
	Cursor m_cursor;
};

export struct InstrumentScreen final : Screen {
	using EnterArg = InstrumentId;

	auto name() const -> CL::StringView override { return "Instrument"; }
	auto shorthand() const -> char override { return 'I'; }
	auto identifier() const -> CL::Option<u8> override { return m_id.value; }
	void enter(InstrumentId id) { m_id = id; }

	auto selected_table(AppData const &data) const -> CL::Option<TableId>
	{
		return data.instruments[m_id.value].table;
	}

	auto selected_instrument(AppData const &) const -> CL::Option<InstrumentId>
	{
		return m_id;
	}

private:
	InstrumentId m_id;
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

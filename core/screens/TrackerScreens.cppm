export module HexKit:TrackerScreens;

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
export import :Grid;
export import :InstrumentScreens;
export import :ProjectScreens;

namespace HexKit {
auto is_chain_empty(ProjectData::Chain const &chain) -> bool
{
	for (int row { 0 }; row < ProjectData::pattern_rows; ++row) {
		auto const &step { chain[row] };
		if (step.phrase.value != empty_value || step.transpose != 0)
			return false;
	}

	return true;
}

auto is_phrase_empty(ProjectData::Phrase const &phrase) -> bool
{
	for (int row { 0 }; row < ProjectData::pattern_rows; ++row) {
		auto const &step { phrase[row] };
		if (step.note != empty_value || step.velocity != empty_value
		    || step.instrument.value != empty_value)
			return false;

		for (int i { 0 }; i < 3; ++i)
			if (step.effects[i].id != empty_value)
				return false;
	}

	return true;
}

auto is_chain_content_empty(
    ProjectData const &project, ProjectData::Chain const &chain) -> bool
{
	for (auto const &step : chain.iter()) {
		if (step.phrase.value != empty_value
		    && !is_phrase_empty(project.phrases[step.phrase.value]))
			return false;
	}

	return true;
}

auto unused_chain(AppData const &data, int skip_row, int skip_column)
    -> CL::Option<u8>
{
	bool used[256] { };

	for (int row { 0 }; row < ProjectData::song_rows; ++row)
		for (int column { 0 }; column < ProjectData::tracks; ++column)
			if ((row != skip_row || column != skip_column)
			    && data.project.song[row][column].value != empty_value)
				used[data.project.song[row][column].value] = true;
	for (int id { 0 }; id < 255; ++id)
		if (!used[id] && is_chain_empty(data.project.chains[id]))
			return static_cast<u8>(id);
	return { };
}

auto unused_phrase(AppData const &data, int chain_id, int skip_row)
    -> CL::Option<u8>
{
	bool used[256] { };

	for (int id { 0 }; id < 256; ++id)
		for (int row { 0 }; row < ProjectData::pattern_rows; ++row)
			if ((id != chain_id || row != skip_row)
			    && data.project.chains[id][row].phrase.value != empty_value)
				used[data.project.chains[id][row].phrase.value] = true;
	for (int id { 0 }; id < 255; ++id)
		if (!used[id] && is_phrase_empty(data.project.phrases[id]))
			return static_cast<u8>(id);
	return { };
}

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
export struct SongScreen final : Screen {
	auto name() const -> CL::StringView override { return "Song"; }

	auto shorthand() const -> char override { return 'S'; }

	auto playback_request(AppData const &) const -> PlaybackRequest override
	{
		return { .mode = PlaybackMode::Song,
			.song_row = static_cast<u8>(m_cursor.row),
			.track = static_cast<u8>(m_cursor.column) };
	}

	auto selected_chain(AppData const &data) const -> CL::Option<ChainId>
	{
		auto const id { data.project.song[m_cursor.row][m_cursor.column] };

		return id.value == empty_value ? CL::Option<ChainId> { }
		                               : CL::Option<ChainId> { id };
	}

	void tick(ScreenContext &ctx) override
	{
		auto &song { ctx.data.project.song };
		m_selection.update(
		    ctx, m_cursor, ProjectData::song_rows, 8,
		    [&](int row, int column) -> GridClipboard::Cell {
			    return { .value = song[row][column].value, .kind = 1 };
		    },
		    [&](int row, int column, GridClipboard::Cell cell) {
			    song[row][column] = ChainId { cell.value };
		    },
		    [&](int row, int column) { song[row][column] = { }; });
		auto &cell { song[m_cursor.row][m_cursor.column] };
		if (m_selection.mode == SelectionMode::None
		    && m_tap.update(ctx.input, m_cursor, cell.value == empty_value)) {
			if (auto id {
			        unused_chain(ctx.data, m_cursor.row, m_cursor.column) };
			    id.is_some())
				cell = ChainId { *id };
		}

		if (m_selection.mode == SelectionMode::None)
			m_editor.update(
			    ctx.input, m_cursor.column, id_value(cell),
			    [&](u8 value) { cell = ChainId { value }; },
			    [&] { cell = { }; }, 254);
		draw_grid(
		    ctx, m_cursor, song_columns, ProjectData::song_rows,
		    [&](int row, int column, GridCell cell) {
			    auto const id { ctx.data.project.song[row][column] };
			    auto const &head { ctx.data.playheads[column] };
			    if (ctx.data.playing && head.active && head.song_row == row)
				    ctx.renderer.draw_glyph(ctx.palette.play_indicator,
				        ctx.font, U'▸', { cell.pos.x() - 8, cell.pos.y() });
			    cell.byte(id_value(id),
			        id.value != empty_value
			            && is_chain_content_empty(ctx.data.project,
			                ctx.data.project.chains[id.value]));
		    },
		    0, false, m_selection.mode == SelectionMode::None, false,
		    &m_selection);
		ctx.data.selected_song_row = static_cast<u8>(m_cursor.row);
		ctx.data.selected_song_track = static_cast<u8>(m_cursor.column);
	}

private:
	Cursor m_cursor;
	GridSelection m_selection;
	GridEditor m_editor;
	EmptyCellTap m_tap;
};

export struct ChainScreen final : Screen {
	using EnterArg = ChainId;

	auto name() const -> CL::StringView override { return "Chain"; }

	auto shorthand() const -> char override { return 'C'; }

	auto playback_request(AppData const &data) const -> PlaybackRequest override
	{
		return { .mode = PlaybackMode::Chain,
			.song_row = data.selected_song_row,
			.track = data.selected_song_track,
			.chain = m_id };
	}

	auto identifier() const -> CL::Option<u8> override { return m_id.value; }

	void enter(ChainId id)
	{
		m_id = id;
		m_cursor = { };
		m_selection.mode = SelectionMode::None;
	}

	auto selected_phrase(AppData const &data) const -> CL::Option<PhraseId>
	{
		auto const id { data.project.chains[m_id.value][m_cursor.row].phrase };

		return id.value == empty_value ? CL::Option<PhraseId> { }
		                               : CL::Option<PhraseId> { id };
	}

	void tick(ScreenContext &ctx) override
	{
		auto &chain { ctx.data.project.chains[m_id.value] };
		m_selection.update(
		    ctx, m_cursor, ProjectData::pattern_rows, 2,
		    [&](int row, int column) -> GridClipboard::Cell {
			    auto const &step { chain[row] };
			    return { .value
				    = column == 0 ? step.phrase.value : step.transpose,
				    .kind = static_cast<u8>(2 + column) };
		    },
		    [&](int row, int column, GridClipboard::Cell cell) {
			    if (column == 0)
				    chain[row].phrase = PhraseId { cell.value };
			    else
				    chain[row].transpose = cell.value;
		    },
		    [&](int row, int column) {
			    if (column == 0)
				    chain[row].phrase = { };
			    else
				    chain[row].transpose = ChainStep { }.transpose;
		    });
		auto &step { chain[m_cursor.row] };
		if (m_selection.mode == SelectionMode::None && m_cursor.column == 0
		    && m_tap.update(
		        ctx.input, m_cursor, step.phrase.value == empty_value)) {
			if (auto id { unused_phrase(ctx.data, m_id.value, m_cursor.row) };
			    id.is_some())
				step.phrase = PhraseId { *id };
		}

		if (m_selection.mode == SelectionMode::None)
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
		draw_grid(
		    ctx, m_cursor, chain_columns, ProjectData::pattern_rows,
		    [&](int row, int column, GridCell cell) {
			    auto const &step { chain[row] };
			    if (column == 0 && ctx.data.playing) {
				    for (auto const &head : ctx.data.playheads.iter())
					    if (head.active && head.chain.value == m_id.value
					        && head.chain_row == row) {
						    ctx.renderer.draw_glyph(ctx.palette.play_indicator,
						        ctx.font, U'▸',
						        { cell.pos.x() - 8, cell.pos.y() });
						    break;
					    }
			    }
			    cell.byte(column == 0 ? id_value(step.phrase)
			                          : CL::Option<u8> { step.transpose },
			        column == 0 && step.phrase.value != empty_value
			            && is_phrase_empty(
			                ctx.data.project.phrases[step.phrase.value]));
		    },
		    0, false, m_selection.mode == SelectionMode::None, false,
		    &m_selection);
		ctx.data.selected_chain = m_id;
		ctx.data.selected_chain_row = static_cast<u8>(m_cursor.row);
	}

private:
	ChainId m_id;
	Cursor m_cursor;
	GridSelection m_selection;
	GridEditor m_editor;
	EmptyCellTap m_tap;
};

export struct PhraseScreen final : Screen {
	using EnterArg = PhraseId;

	auto name() const -> CL::StringView override { return "Phrase"; }

	auto shorthand() const -> char override { return 'P'; }

	auto playback_request(AppData const &data) const -> PlaybackRequest override
	{
		return {
			.mode = PlaybackMode::Phrase,
			.song_row = data.selected_song_row,
			.track = data.selected_song_track,
			.chain_row = data.selected_chain_row,
			.chain = data.selected_chain,
			.phrase = m_id,
		};
	}

	auto identifier() const -> CL::Option<u8> override { return m_id.value; }

	void enter(PhraseId id)
	{
		m_id = id;
		m_cursor = { };
		m_selection.mode = SelectionMode::None;
	}

	auto selected_instrument(AppData const &data) const
	    -> CL::Option<InstrumentId>
	{
		auto const &phrase { data.project.phrases[m_id.value] };

		for (int row { m_cursor.row }; row >= 0; --row) {
			auto const id { phrase[row].instrument };
			if (id.value != empty_value)
				return CL::Option<InstrumentId> { id };
		}

		return CL::Option<InstrumentId> { InstrumentId { 0 } };
	}

	auto selected_note(AppData const &data) const -> CL::Option<u8> override
	{
		auto const &phrase { data.project.phrases[m_id.value] };

		for (int row { m_cursor.row }; row >= 0; --row) {
			auto const note { phrase[row].note };
			if (note != empty_value)
				return note <= 127 ? CL::Option<u8> { note }
				                   : CL::Option<u8> { };
		}

		return { };
	}

	void tick(ScreenContext &ctx) override
	{
		auto &phrase { ctx.data.project.phrases[m_id.value] };
		m_selection.update(
		    ctx, m_cursor, ProjectData::pattern_rows, 9,
		    [&](int row, int column) -> GridClipboard::Cell {
			    auto const &step { phrase[row] };
			    u8 value { };
			    if (column == 0)
				    value = step.note;
			    else if (column == 1)
				    value = step.velocity;
			    else if (column == 2)
				    value = step.instrument.value;
			    else {
				    auto const &effect { step.effects[(column - 3) / 2] };
				    value
				        = (column - 3) % 2 == 0 ? effect.id : effect.parameter;
			    }
			    return { .value = value,
				    .kind = static_cast<u8>(
				        column < 3 ? 4 + column : 7 + (column - 3) % 2) };
		    },
		    [&](int row, int column, GridClipboard::Cell cell) {
			    auto &step { phrase[row] };
			    if (column == 0)
				    step.note = cell.value;
			    else if (column == 1)
				    step.velocity = cell.value;
			    else if (column == 2)
				    step.instrument = InstrumentId { cell.value };
			    else {
				    auto &effect { step.effects[(column - 3) / 2] };
				    if ((column - 3) % 2 == 0)
					    effect.id = cell.value;
				    else
					    effect.parameter = cell.value;
			    }
		    },
		    [&](int row, int column) {
			    auto &step { phrase[row] };
			    if (column == 0)
				    step.note = empty_value;
			    else if (column == 1)
				    step.velocity = empty_value;
			    else if (column == 2)
				    step.instrument = { };
			    else {
				    auto &effect { step.effects[(column - 3) / 2] };
				    if ((column - 3) % 2 == 0)
					    effect = { };
				    else
					    effect.parameter = 0;
			    }
		    });
		auto &step { phrase[m_cursor.row] };
		int const column { m_cursor.column };
		int max_value { 254 };
		if (column <= 1)
			max_value = 127;
		else if (column >= 3 && (column - 3) % 2 == 1)
			max_value = 255;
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

			if (m_selection.mode == SelectionMode::None)
				m_editor.update(
				    ctx.input, column, current,
				    [&](u8 value) {
					    switch (column) {
					    case 0:
						    step.note = value;
						    if (step.velocity == empty_value)
							    step.velocity = m_editor.last[1];
						    if (step.instrument.value == empty_value)
							    step.instrument = ctx.data.focused_instrument;
						    if (*ctx.config.get_value("core/note_preview")
						            ->value.get<bool>())
							    ctx.data.note_preview = AppData::NotePreview {
								    step.instrument.value, step.note,
								    step.velocity
							    };
						    break;
					    case 1:
						    step.velocity = value;
						    break;
					    case 2:
						    step.instrument = InstrumentId { value };
						    ctx.data.focused_instrument = step.instrument;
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
				    max_value, column == 0 ? 12 : 0, column == 0 ? 12 : 16);
		}

		draw_grid(
		    ctx, m_cursor, phrase_columns, ProjectData::pattern_rows,
		    [&](int row, int column, GridCell cell) {
			    auto const &step { phrase[row] };
			    if (column == 0 && ctx.data.playing) {
				    for (auto const &head : ctx.data.playheads.iter())
					    if (head.active && head.phrase.value == m_id.value
					        && head.phrase_row == row) {
						    ctx.renderer.draw_glyph(ctx.palette.play_indicator,
						        ctx.font, U'▸',
						        { cell.pos.x() - 8, cell.pos.y() });
						    break;
					    }
			    }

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
		    0, true, m_selection.mode == SelectionMode::None, false,
		    &m_selection);
	}

private:
	PhraseId m_id;
	Cursor m_cursor;
	GridSelection m_selection;
	GridEditor m_editor { .last = { 60, 0x7f, 0 } };
};

}

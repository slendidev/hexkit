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
			if (step.effects[i].id != empty_value
			    || step.effects[i].parameter != 0)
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

template<typename IsEmpty>
auto unused_id(bool const (&used)[256], IsEmpty is_empty) -> CL::Option<u8>
{
	for (int id { 0 }; id < 255; ++id)
		if (!used[id] && is_empty(id))
			return static_cast<u8>(id);
	return { };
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
	return unused_id(
	    used, [&](int id) { return is_chain_empty(data.project.chains[id]); });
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
	return unused_id(used,
	    [&](int id) { return is_phrase_empty(data.project.phrases[id]); });
}

// A slot is available only if it is both unreferenced and pristine.
auto instrument_empty(Instrument const &i) -> bool
{
	if (i.type || !i.name.is_empty() || !i.transpose || i.table_tick != 1
	    || !i.sample_path.is_empty() || i.sample.size()
	    || i.sample.soundfont.get())
		return false;

	for (usize n { }; n < i.parameters.size(); ++n)
		if (i.parameters.get(n) != i.parameters.definition(n).default_value)
			return false;

	for (auto const &m : i.mods.iter()) {
		InstrumentMod const d { };
		if (m.type != d.type || m.target != d.target || m.depth != d.depth
		    || m.attack != d.attack || m.hold != d.hold || m.decay != d.decay
		    || m.sustain != d.sustain || m.release != d.release
		    || m.peak != d.peak || m.oscillator != d.oscillator
		    || m.trigger != d.trigger || m.frequency != d.frequency
		    || m.source != d.source || m.low != d.low || m.high != d.high)
			return false;
	}

	for (auto rate : i.table_fx_rates.iter())
		if (rate != 1)
			return false;

	for (auto const &step : i.table.iter()) {
		if (step.transpose || step.transpose_set || step.volume != empty_value)
			return false;

		for (auto const &fx : step.effects.iter())
			if (fx.id != empty_value || fx.parameter)
				return false;
	}

	return true;
}

struct CloneSlots {
	bool chains[256] { }, phrases[256] { }, instruments[256] { };

	explicit CloneSlots(AppData const &data)
	{
		auto const &p { data.project };
		for (auto const &row : p.song.iter())
			for (auto id : row.iter())
				chains[id.value] = true;

		for (auto const &chain : p.chains.iter())
			for (auto const &step : chain.iter())
				phrases[step.phrase.value] = true;

		for (auto const &phrase : p.phrases.iter())
			for (auto const &step : phrase.iter())
				instruments[step.instrument.value] = true;

		instruments[data.focused_instrument.value] = true;
		for (int n { }; n < 255; ++n) {
			chains[n] |= !is_chain_empty(p.chains[n]);
			phrases[n] |= !is_phrase_empty(p.phrases[n]);
			instruments[n] |= !instrument_empty(p.instruments[n]);
		}
	}

	static auto take(bool (&used)[256]) -> u8
	{
		for (int n { }; n < 255; ++n)
			if (!used[n]) {
				used[n] = true;
				return static_cast<u8>(n);
			}
		return empty_value;
	}
};

void copy_instrument(AppData &data, u8 from, u8 to)
{
	auto const &source { data.project.instruments[from] };
	auto &target { data.project.instruments[to] };
	auto const generation { target.sample.generation + 1 };
	target.type = source.type;
	target.name = source.name;
	target.transpose = source.transpose;
	target.table_tick = source.table_tick;
	target.table_fx_rates = source.table_fx_rates;
	target.table = source.table;
	target.mods = source.mods;
	target.sample_path = source.sample_path;
	target.sample = source.sample;
	target.sample.generation = generation;
	target.parameters.reset(data.instrument_types[source.type].parameters);
	for (usize n { }; n < source.parameters.size(); ++n)
		target.parameters.set(n, source.parameters.get(n));
}

// Each additional EDIT press while MOD remains held upgrades the clone.
// Reserve every destination before changing any project data.
auto clone_reference(AppData &data, u8 &reference, int kind, int depth) -> bool
{
	if (reference == empty_value)
		return false;

	CloneSlots slots { data };
	auto &p { data.project };

	if (kind == 2) {
		auto const dest { CloneSlots::take(slots.instruments) };
		if (dest == empty_value)
			return false;
		copy_instrument(data, reference, dest);
		reference = dest;
		return true;
	}

	if (kind == 1) {
		auto const dest { CloneSlots::take(slots.phrases) };
		if (dest == empty_value)
			return false;
		p.phrases[dest] = p.phrases[reference];
		reference = dest;
		return true;
	}

	if (depth == 1) {
		auto const dest { CloneSlots::take(slots.chains) };
		if (dest == empty_value)
			return false;
		p.chains[dest] = p.chains[reference];
		reference = dest;
		return true;
	}

	u8 map[256];
	for (auto &id : map)
		id = empty_value;

	auto &chain { p.chains[reference] };
	for (auto const &step : chain.iter()) {
		auto const phrase { step.phrase.value };
		if (phrase == empty_value)
			continue;

		if (depth == 2 && map[phrase] == empty_value) {
			map[phrase] = CloneSlots::take(slots.phrases);
			if (map[phrase] == empty_value)
				return false;
		} else {
			for (auto const &note : p.phrases[phrase].iter()) {
				auto const id { note.instrument.value };
				if (id != empty_value && map[id] == empty_value) {
					map[id] = CloneSlots::take(slots.instruments);
					if (map[id] == empty_value)
						return false;
				}
			}
		}
	}

	for (int n { }; n < 255; ++n) {
		if (map[n] != empty_value) {
			if (depth == 2)
				p.phrases[map[n]] = p.phrases[n];
			else
				copy_instrument(data, static_cast<u8>(n), map[n]);
		}
	}

	bool visited[256] { };
	for (auto &step : chain.iter()) {
		auto &id { step.phrase.value };
		if (id == empty_value)
			continue;

		if (depth == 2) {
			id = map[id];
		} else if (!visited[id]) {
			visited[id] = true;
			for (auto &note : p.phrases[id].iter())
				if (note.instrument.value != empty_value)
					note.instrument.value = map[note.instrument.value];
		}
	}

	return true;
}

struct CloneShortcut {
	int depth { };
	bool armed { };

	auto update(ScreenContext &ctx, GridSelection &selection, u8 &id, int kind,
	    bool eligible = true) -> bool
	{
		auto const &input { ctx.input };
		if (!input.held(&InputState::mod) || input.navigation_moved()
		    || input.page_changed() || input.pressed(&InputState::up)
		    || input.pressed(&InputState::down)
		    || input.pressed(&InputState::left)
		    || input.pressed(&InputState::right)) {
			armed = false;
			depth = 0;
		}

		if (eligible && id != empty_value && input.held(&InputState::mod)
		    && input.pressed(&InputState::alt)) {
			armed = selection.mode == SelectionMode::None;
			depth = 0;
		}

		if (!input.held(&InputState::mod) || !armed || !eligible
		    || !input.pressed(&InputState::enter)
		    || input.held(&InputState::alt))
			return false;

		selection.mode = SelectionMode::None;
		selection.copy_pending = false;
		if (depth < (kind == 0 ? 3 : 1)) {
			if (clone_reference(ctx.data, id, kind, depth + 1)) {
				++depth;
				ctx.data.status_hint = depth == 3 ? "Cloned instruments"
				    : depth == 2                  ? "Cloned phrases"
				                                  : "Cloned";
				if (kind == 2)
					ctx.data.focused_instrument = InstrumentId { id };
			} else
				ctx.data.status_hint = "No free clone slots";
		}
		return true;
	}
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
export struct SongScreen final : Screen {
	void leave() noexcept override { m_clone = { }; }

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
		if (!m_clone.update(
		        ctx, m_selection, song[m_cursor.row][m_cursor.column].value, 0))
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
	CloneShortcut m_clone;
	GridEditor m_editor;
	EmptyCellTap m_tap;
};

export struct ChainScreen final : Screen {
	void leave() noexcept override { m_clone = { }; }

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
		m_clone = { };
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
		auto cell_value = [&](int row, int column) -> u8 & {
			auto &step { chain[row] };

			return column == 0 ? step.phrase.value : step.transpose;
		};
		auto clear_cell = [&](int row, int column) {
			cell_value(row, column)
			    = column == 0 ? empty_value : ChainStep { }.transpose;
		};
		if (!m_clone.update(ctx, m_selection, chain[m_cursor.row].phrase.value,
		        1, m_cursor.column == 0))
			m_selection.update(
			    ctx, m_cursor, ProjectData::pattern_rows, 2,
			    [&](int row, int column) -> GridClipboard::Cell {
				    return { .value = cell_value(row, column),
					    .kind = static_cast<u8>(2 + column) };
			    },
			    [&](int row, int column, GridClipboard::Cell cell) {
				    cell_value(row, column) = cell.value;
			    },
			    clear_cell);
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
				    cell_value(m_cursor.row, m_cursor.column) = value;
			    },
			    [&] { clear_cell(m_cursor.row, m_cursor.column); },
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
	CloneShortcut m_clone;
	GridEditor m_editor;
	EmptyCellTap m_tap;
};

export struct PhraseScreen final : Screen {
	void leave() noexcept override
	{
		m_clone = { };
		m_fx_picker = { };
	}
	auto modal_active() const -> bool override
	{
		return m_fx_picker.active || m_fx_picker.wait_release;
	}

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
		m_clone = { };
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
		if (m_cursor.column >= 3 && (m_cursor.column - 3) % 2 == 0
		    && m_selection.mode == SelectionMode::None) {
			auto &effect {
				phrase[m_cursor.row].effects[(m_cursor.column - 3) / 2]
			};
			auto id { selected_instrument(ctx.data) };
			if (m_fx_picker.update(ctx, effect, m_editor, m_cursor.column,
			        ctx.data.project.instruments[id ? id->value : 0], false))
				return;
		}
		auto cell_value = [&](int row, int column) -> u8 & {
			auto &step { phrase[row] };
			if (column == 0)
				return step.note;
			if (column == 1)
				return step.velocity;
			if (column == 2)
				return step.instrument.value;
			auto &effect { step.effects[(column - 3) / 2] };
			return (column - 3) % 2 == 0 ? effect.id : effect.parameter;
		};
		if (!m_clone.update(ctx, m_selection,
		        phrase[m_cursor.row].instrument.value, 2, m_cursor.column == 2))
			m_selection.update(
			    ctx, m_cursor, ProjectData::pattern_rows, 9,
			    [&](int row, int column) -> GridClipboard::Cell {
				    return { .value = cell_value(row, column),
					    .kind = static_cast<u8>(
					        column < 3 ? 4 + column : 7 + (column - 3) % 2) };
			    },
			    [&](int row, int column, GridClipboard::Cell cell) {
				    cell_value(row, column) = cell.value;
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

			if (m_selection.mode == SelectionMode::None
			    && (column < 3 || (column - 3) % 2 != 0))
				m_editor.update(
				    ctx.input, column, current,
				    [&](u8 value) {
					    switch (column) {
					    case 0:
						    if (ctx.data.project.scale_lock) {
							    int direction {
								    step.note <= 127 && value < step.note ? -1
								                                          : 1
							    };
							    int n { value };
							    while (n >= 12 && n <= 127
							        && !ctx.data.project.scale_contains(n))
								    n += direction;

							    if (n < 12 || n > 127) {
								    if (step.note <= 127) {
									    m_editor.value = m_editor.last[0]
									        = step.note;
									    break;
								    }

								    n = value;
								    while (!ctx.data.project.scale_contains(n))
									    --n;
							    }

							    value = static_cast<u8>(n);
							    m_editor.value = m_editor.last[0] = value;
						    }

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

		if (m_cursor.column >= 3 && m_selection.mode == SelectionMode::None) {
			auto id { selected_instrument(ctx.data) };
			ctx.data.status_hint = effect_status(
			    phrase[m_cursor.row].effects[(m_cursor.column - 3) / 2],
			    ctx.data.project.instruments[id ? id->value : 0], false);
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
	CloneShortcut m_clone;
	EffectPicker m_fx_picker;
	GridEditor m_editor { .last = { 60, 0x7f, 0 } };
};

}

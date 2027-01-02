export module HexKit:AppData;

import CommonLib;
import :Config;
import :Instruments;
import :DX7;
import :Sample;

export namespace HexKit {

inline constexpr u8 empty_value { 0xff };
inline constexpr u8 note_off { 0xfe };

struct ChainId {
	u8 value { empty_value };
};

struct PhraseId {
	u8 value { empty_value };
};

struct InstrumentId {
	u8 value { empty_value };
};

struct PlayableInstrumentId {
	static auto from_byte(u8 value) -> CL::Option<PlayableInstrumentId>
	{
		if (value == empty_value)
			return { };

		return CL::Option<PlayableInstrumentId> { PlayableInstrumentId {
			value } };
	}

	auto value() const -> u8 { return m_value; }

private:
	explicit PlayableInstrumentId(u8 value)
	    : m_value { value }
	{
	}
	u8 m_value;
};

inline constexpr u8 effect_volume { 0x00 };
inline constexpr u8 effect_hop { 0x01 };
inline constexpr u8 effect_tho { 0x02 };
inline constexpr u8 effect_slide { 0x03 };
inline constexpr u8 effect_pitch_up { 0x04 };
inline constexpr u8 effect_pitch_down { 0x05 };
inline constexpr u8 effect_legato { 0x06 };
inline constexpr u8 effect_vibrato { 0x07 };
inline constexpr u8 effect_probability { 0x08 };
inline constexpr u8 effect_ratchet { 0x09 };
inline constexpr u8 effect_groove { 0x0a };
// 0x10 through 0x8b address MatrixFM's serialized byte parameters.
inline constexpr u8 effect_parameter_base { 0x10 };
inline constexpr u8 effect_parameter_limit { effect_parameter_base
	+ MatrixFMVoice::parameter_count };

struct Effect {
	u8 id { empty_value };
	u8 parameter { };
};

struct ChainStep {
	PhraseId phrase;
	u8 transpose { };
};

struct PatternStep {
	u8 note { empty_value };
	u8 velocity { empty_value };
	CL::Array<Effect, 3> effects { };
};

struct PhraseStep : PatternStep {
	InstrumentId instrument;
};

enum class PlaybackMode { Song, Chain, Phrase };

struct PlaybackRequest {
	PlaybackMode mode { PlaybackMode::Song };
	u8 song_row { }, track { }, chain_row { };
	ChainId chain { };
	PhraseId phrase { };
};

struct TrackPlayhead {
	u8 sounding_note { empty_value };
	bool active { };
	u8 song_row { }, chain_row { }, phrase_row { };
	ChainId chain;
	PhraseId phrase;
	bool table_active { };
	InstrumentId table_instrument;
	u8 table_row { };
	CL::Array<u8, 3> table_fx_rows { };
};

struct TableStep {
	u8 transpose { };
	bool transpose_set { };
	u8 volume { empty_value };
	CL::Array<Effect, 3> effects { };
};

enum class ModType : u8 { Off, Ahd, Adsr, Drum, Lfo, Trig, Tracking, Count };
enum class ModTarget : u8 {
	Volume,
	Pan,
	Cutoff,
	Resonance,
	Dry,
	Chorus,
	Delay,
	Reverb,
	ModAmount,
	ModRate,
	ModBoth,
	Count
};

struct InstrumentMod {
	u8 type { };
	u8 target { };
	u8 depth { 255 };
	u8 attack { }, hold { }, decay { 24 }, sustain { 192 }, release { 24 };
	u8 peak { 16 }, oscillator { }, trigger { 1 }, frequency { 4 }, source { };
	u8 low { }, high { 127 };
};

struct Instrument {
	CL::Array<InstrumentMod, 4> mods { };
	CL::Array<TableStep, 16> table { };
	CL::Array<u8, 3> table_fx_rates { 1, 1, 1 };
	usize type { };
	CL::FixedString<12> name;
	bool transpose { true };
	u8 table_tick { 1 };
	ParameterStore parameters;
	CL::Path sample_path;
	SampleData sample;
};

struct ProjectData {
	explicit ProjectData(InstrumentRegistry const &instrument_types)
	{
		project_name = CL::FixedString<12>("NeonHaze");
		project_config.register_byte("tempo", "Tempo", 120, 1, 255);

		for (usize i { 0 }; i < instruments.size(); ++i)
			instruments[i].parameters.reset(instrument_types[0].parameters);
	}

	void randomize_name(u64 seed)
	{
		constexpr char const *adjectives[] {
			"Neon",
			"Feral",
			"Ghost",
			"Lunar",
			"Solar",
			"Velvet",
			"Silent",
			"Acid",
			"Rusty",
			"Pale",
			"Wild",
			"Void",
			"Dark",
			"Glass",
			"Vivid",
			"Lost",
		};
		constexpr char const *nouns[] {
			"Echo",
			"Haze",
			"Pulse",
			"Bloom",
			"Dusk",
			"Waves",
			"Drift",
			"Frost",
			"Orbit",
			"Storm",
			"Dream",
			"Noise",
			"Dust",
			"Flare",
			"Rift",
			"Ember",
		};
		CL::Random random { seed };
		auto const adjective {
			random.below(sizeof(adjectives) / sizeof(*adjectives)),
		};
		auto const noun { random.below(sizeof(nouns) / sizeof(*nouns)) };
		auto const generated {
			CL::format("{}{}", CL::StringView(adjectives[adjective]),
			    CL::StringView(nouns[noun])),
		};
		project_name = CL::FixedString<12>(generated.view());
	}

	static constexpr int song_rows { 16 };
	static constexpr int tracks { 8 };
	static constexpr int pattern_rows { 16 };

	struct MixerChannel {
		u8 volume { 255 }, pan { 128 }, chorus { 255 }, delay { 255 },
		    reverb { 255 };
		u8 dj_filter { 128 };
		bool mute { }, solo { };
	};
	static auto dj_cutoff(u8 value) -> double
	{
		return 20.0
		    * CL::Math::pow(
		        1000.0, value < 128 ? value / 127.0 : (value - 129) / 126.0);
	}

	CL::Array<MixerChannel, tracks> mixer { };
	u8 master_volume { 255 }, master_dj_filter { 128 };

	using Chain = CL::Array<ChainStep, pattern_rows>;
	using Phrase = CL::Array<PhraseStep, pattern_rows>;

	CL::Array<CL::Array<ChainId, tracks>, song_rows> song { };
	CL::Array<Chain, 256> chains { };
	CL::Array<Phrase, 256> phrases { };
	CL::Array<Instrument, 256> instruments { };
	auto name_without_empty_cells() const -> CL::FixedString<12>
	{
		char chars[12] { };
		usize length { };

		for (usize i { }; i < project_name.size(); ++i) {
			char c { project_name.data()[i] };
			if (c != '-' && c != ' ')
				chars[length++] = c;
		}

		return CL::FixedString<12>(CL::StringView(chars, length));
	}

	CL::FixedString<12> project_name;
	ConfigStore project_config;
	i8 transpose { };
	u8 scale_lock { }, scale_root { }, scale_type { };

	static constexpr CL::StringView scale_names[] {
		"Major",
		"Natural minor",
		"Harmonic minor",
		"Melodic minor",
		"Dorian",
		"Phrygian",
		"Lydian",
		"Mixolydian",
		"Locrian",
		"Major pentatonic",
		"Minor pentatonic",
		"Blues",
	};

	static constexpr int scale_count { 12 };

	bool scale_contains(int note) const
	{
		constexpr unsigned masks[] { 0xab5, 0x5ad, 0x9ad, 0xaad, 0x6ad, 0x5ab,
			0xad5, 0x6b5, 0x56b, 0x295, 0x4a9, 0x4e9 };
		return !scale_lock
		    || (masks[scale_type] & (1u << ((note + 12 - scale_root) % 12)));
	}

	static constexpr int groove_count { 16 }, groove_steps { 16 };

	struct Groove {
		u8 length { 1 };
		CL::Array<u8, groove_steps> ticks { 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6,
			6, 6, 6, 6 };
	};

	CL::Array<Groove, groove_count> grooves { };

	int groove_ticks(unsigned slot, u64 row) const
	{
		auto const &g { grooves[slot] };
		return g.ticks[row % g.length];
	}
};

struct AppData {
	AppData()
	    : instrument_types { make_registry() }
	    , project { instrument_types }
	{
	}

	static auto make_registry() -> InstrumentRegistry
	{
		InstrumentRegistry registry;
		auto const matrix { register_builtin_instruments(registry) };
		registry.set_importer(matrix,
		    InstrumentImport {
		        .title = "Import DX7 SysEx",
		        .extension = ".syx",
		        .description = "DX7",
		        .max_index = 31,
		        .load = load_dx7,
		    });

		return registry;
	}

	InstrumentRegistry instrument_types;
	ProjectData project;
	bool playing { };
	bool sidebar_hidden { };
	bool screen_chrome_hidden { };
	CL::Path user_data_directory;
	CL::Path file_manager_directory { "." };
	bool preset_picker_requested { };
	InstrumentId preset_picker_instrument;
	struct NotePreview {
		u8 instrument, note, velocity;
	};
	CL::Option<NotePreview> note_preview;
	u8 selected_song_row { }, selected_song_track { }, selected_chain_row { };
	ChainId selected_chain;
	InstrumentId focused_instrument { 0 };
	CL::Array<TrackPlayhead, ProjectData::tracks> playheads { };
	float channel_peaks[ProjectData::tracks][2] { };
	CL::String status_hint;
	bool text_keyboard_requested { }, text_keyboard_completed { },
	    text_keyboard_accepted { };
	bool text_keyboard_filename { };
	CL::String text_keyboard_title, text_keyboard_initial, text_keyboard_value;
	bool file_picker_requested { };
	bool file_picker_completed { };
	bool file_picker_accepted { };
	CL::Path file_picker_path;
	CL::String file_picker_title { "Select file" };
	CL::String file_picker_extension;
	CL::Path file_picker_initial_directory { "." };
	enum class ProjectAction { None, Save, Load, Render, RenderStems, New };
	ProjectAction project_action { };
	CL::String confirmation_question;
	CL::String project_message;
};
}

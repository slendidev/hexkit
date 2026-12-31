export module HexKit:AppData;

import CommonLib;
import :Config;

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
struct TableId {
	u8 value { empty_value };
};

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

struct Instrument {
	TableId table;
};

struct AppData {
	AppData() { project_config.register_byte("tempo", "Tempo", 120, 1, 255); }

	static constexpr int song_rows { 16 };
	static constexpr int tracks { 8 };
	static constexpr int pattern_rows { 16 };

	using Chain = CL::Array<ChainStep, pattern_rows>;
	using Phrase = CL::Array<PhraseStep, pattern_rows>;
	using Table = CL::Array<PatternStep, pattern_rows>;

	CL::Array<CL::Array<ChainId, tracks>, song_rows> song { };
	CL::Array<Chain, 256> chains { };
	CL::Array<Phrase, 256> phrases { };
	CL::Array<Table, 256> tables { };
	CL::Array<Instrument, 256> instruments { };
	ConfigStore project_config;
};

}

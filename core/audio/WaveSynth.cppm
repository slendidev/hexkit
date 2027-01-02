export module HexKit:WaveSynth;

import CommonLib;
import :InstrumentTypes;
import :InstrumentFormatting;
import :WaveSynthVoice;

export namespace HexKit {

namespace InstrumentParameters {
inline ParameterDefinition const wave[] {
	{ "SHP", "Shape", 2, 0, 8, format_shape },
	{ "SIZ", "Size", 63, 0, 255, format_size },
	{ "FLT", "Filter", 5, 0, 5, format_filter },
	{ "CUT", "Cutoff", 255 },
	{ "RES", "Resonance" },
	{ "DRY", "Dry volume", 255 },
	{ "CHO", "Chorus send" },
	{ "DEL", "Delay send" },
	{ "REV", "Reverb send" },
	{ "MUL", "Multiply", 0, 0, 15 },
	{ "WRP", "Warp", 128 },
	{ "SCN", "Scan" },
	{ "MIR", "Mirror", 0, 0, 1 },
	{ "AMP", "Drive" },
	{ "PAN", "Pan", 128 },
};

}

struct WaveSynth {
	static void configure_type(InstrumentType &type)
	{
		type.presets = { .names = &wave_preset_names,
			.configure = &configure_wave_preset,
			.marker = ".factory-v3",
			.old_count = 12 };
	}

	static auto create_voice() -> CL::Box<InstrumentVoice>
	{
		return CL::Box<WaveSynthVoice>();
	}

	static auto name() -> CL::FixedString<12> { return "WaveSynth"; }

	static auto parameters() -> CL::Span<ParameterDefinition const>
	{
		return CL::Span<ParameterDefinition const>(InstrumentParameters::wave,
		    sizeof(InstrumentParameters::wave) / sizeof(ParameterDefinition));
	}

	static void edit(InstrumentEditor &editor)
	{
		editor.parameter_header(0);
		editor.parameter_columns(1);
	}
};

}

export module HexKit:Sampler;

import CommonLib;
import :InstrumentTypes;
import :InstrumentFormatting;
import :SamplerVoice;

export namespace HexKit {

namespace InstrumentParameters {
inline ParameterDefinition const sampler[] {
	{ "SLC", "Slices" },
	{ "PLY", "Play", 0, 0, 4, format_play },
	{ "DTN", "Detune", 128 },
	{ "DEG", "Degrade" },
	{ "FLT", "Filter", 5, 0, 5, format_filter },
	{ "CUT", "Cutoff", 255 },
	{ "RES", "Resonance" },
	{ "DRY", "Dry volume", 255 },
	{ "CHO", "Chorus send" },
	{ "DEL", "Delay send" },
	{ "REV", "Reverb send" },
	{ "STA", "Start" },
	{ "LEN", "Length", 255 },
	{ "LOP", "Loop start" },
};
}

struct Sampler {
	static auto create_voice() -> CL::Box<InstrumentVoice>
	{
		return CL::Box<SamplerVoice>();
	}

	static auto name() -> CL::FixedString<12> { return "Sampler"; }

	static auto parameters() -> CL::Span<ParameterDefinition const>
	{
		return CL::Span<ParameterDefinition const>(
		    InstrumentParameters::sampler,
		    sizeof(InstrumentParameters::sampler)
		        / sizeof(ParameterDefinition));
	}

	static void edit(InstrumentEditor &editor)
	{
		editor.sample_file_header();
		editor.parameter_columns(0);
	}
};

}

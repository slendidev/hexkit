export module HexKit:SF2Synth;

import CommonLib;
import :InstrumentTypes;
import :InstrumentFormatting;
import :SF2SynthVoice;

export namespace HexKit {

namespace InstrumentParameters {
inline ParameterDefinition const sf2[] {
	{ "PRG", "Preset index" },
	{ "FLT", "Filter", 5, 0, 5, format_filter },
	{ "CUT", "Cutoff", 255 },
	{ "RES", "Resonance" },
	{ "DRY", "Dry volume", 255 },
	{ "CHO", "Chorus send" },
	{ "DEL", "Delay send" },
	{ "REV", "Reverb send" },
};

}

struct SF2Synth {
	static void configure_type(InstrumentType &type)
	{
		type.load_sample = &load_soundfont;
		type.sample_format = SampleFormat::SoundFont;
		type.sample_title = "Select SF2";
		type.sample_extension = ".sf2";
		type.soundfont_programs = true;
	}

	static auto create_voice() -> CL::Box<InstrumentVoice>
	{
		return CL::Box<SF2SynthVoice>();
	}

	static auto name() -> CL::FixedString<12> { return "SF2Synth"; }

	static auto parameters() -> CL::Span<ParameterDefinition const>
	{
		return CL::Span<ParameterDefinition const>(InstrumentParameters::sf2,
		    sizeof(InstrumentParameters::sf2) / sizeof(ParameterDefinition));
	}

	static void edit(InstrumentEditor &editor)
	{
		editor.sample_file_header();
		editor.parameter_columns(0);
	}
};

}

export module HexKit:PrismSynth;

import CommonLib;
import :InstrumentTypes;
import :InstrumentFormatting;
import :PrismSynthVoice;

export namespace HexKit {

namespace InstrumentParameters {

inline auto format_prism_engine(u8 value) -> CL::String
{
	constexpr char const *names[] { "Analog VCF", "Phase dist", "FM bank 1",
		"FM bank 2", "FM bank 3", "Wave terrain", "String machine", "Chiptune",
		"Analog", "Waveshape", "Two-op FM", "Grain", "Additive", "Wavetable",
		"Chord", "Speech", "Swarm", "Noise", "Particle", "String", "Modal",
		"Bass drum", "Snare drum", "Hi-hat" };
	return CL::String(names[value < 24 ? value : 8]);
}

inline ParameterDefinition const prism[] {
	{ "ENG", "Engine", 8, 0, 23, format_prism_engine },
	{ "HAR", "Harmonics", 128 },
	{ "TIM", "Timbre", 128 },
	{ "MRP", "Morph", 128 },
	{ "DEC", "Decay", 128 },
	{ "COL", "LPG colour", 128 },
	{ "AUX", "Aux mix" },
	{ "AMP", "Level", 255 },
	{ "PAN", "Pan", 128 },
	{ "REL", "Release", 128 },
	{ "FLT", "Filter", 5, 0, 5, format_filter },
	{ "CUT", "Cutoff", 255 },
	{ "RES", "Resonance" },
	{ "DRY", "Dry volume", 255 },
	{ "CHO", "Chorus send" },
	{ "DEL", "Delay send" },
	{ "REV", "Reverb send" },
};
static_assert(
    sizeof(prism) / sizeof(ParameterDefinition) == PrismSynthVoice::Count);
} // namespace InstrumentParameters

struct PrismSynth {
	static void configure_type(InstrumentType &type)
	{
		type.parameter_effects = true;
		type.presets = { .names = &prism_preset_names,
			.configure = &configure_prism_preset,
			.marker = ".factory-v1" };
	}

	static auto name() -> CL::FixedString<12> { return "PrismSynth"; }

	static auto create_voice() -> CL::Box<InstrumentVoice>
	{
		return CL::Box<PrismSynthVoice>();
	}

	static auto parameters() -> CL::Span<ParameterDefinition const>
	{
		return CL::Span<ParameterDefinition const>(
		    InstrumentParameters::prism, PrismSynthVoice::Count);
	}

	static void edit(InstrumentEditor &editor)
	{
		editor.parameter_header(0);
		editor.parameter_columns(1);
	}
};

} // namespace HexKit

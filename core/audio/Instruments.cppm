export module HexKit:Instruments;

export import :InstrumentTypes;
export import :InstrumentVoices;
export import :WaveSynth;
export import :MatrixFM;
export import :PrismSynth;
export import :Sampler;
export import :SF2Synth;

export namespace HexKit {

inline auto register_builtin_instruments(InstrumentRegistry &registry) -> usize
{
	registry.register_type<WaveSynth>();
	registry.register_type<Sampler>();
	registry.register_type<SF2Synth>();
	auto const matrix { registry.register_type<MatrixFM>() };
	registry.register_type<PrismSynth>();
	return matrix;
}

} // namespace HexKit

export module HexKit:InstrumentFormatting;

import CommonLib;

export namespace HexKit::InstrumentParameters {
inline auto format_size(u8 value) -> CL::String
{
	return CL::format("{} samples", (int(value) + 1) * 4);
}

inline auto format_shape(u8 value) -> CL::String
{
	constexpr char const *names[] {
		"Pulse 12.5%",
		"Pulse 25%",
		"Pulse 50%",
		"Pulse 75%",
		"Saw",
		"Triangle",
		"Sine",
		"Pitched noise",
		"Noise",
	};

	return CL::String(names[value < 9 ? value : 0]);
}

inline auto format_filter(u8 value) -> CL::String
{
	constexpr char const *names[] {
		"Lowpass",
		"Highpass",
		"Bandpass",
		"Bandstop",
		"LP>HP",
		"Off",
	};
	return CL::String(names[value < 6 ? value : 5]);
}

inline auto format_play(u8 value) -> CL::String
{
	constexpr char const *names[] {
		"FWD",
		"REV",
		"FWDLOOP",
		"REVLOOP",
		"PINGPONG",
	};

	return CL::String(names[value < 5 ? value : 0]);
}

}

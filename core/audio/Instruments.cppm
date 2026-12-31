module;

#include "../../third_party/TinySoundFont/tsf.h"

export module HexKit:Instruments;

import CommonLib;
import :Sample;

export namespace HexKit {

inline constexpr int ticks_per_row { 6 };
inline constexpr int ticks_per_beat { 24 };

using ParameterFormatter = CL::String (*)(u8);

inline auto format_decimal(u8 value) -> CL::String
{
	return CL::format("{}", value);
}

struct ParameterDefinition {
	CL::FixedString<3> short_name;
	CL::StringView name;
	u8 default_value { };
	u8 min { };
	u8 max { 255 };
	ParameterFormatter format { format_decimal };
};

class ParameterSchema {
public:
	ParameterSchema() = default;
	ParameterSchema(ParameterSchema const &) = delete;
	auto operator=(ParameterSchema const &) -> ParameterSchema & = delete;

	auto register_byte(CL::StringView short_name, CL::StringView name,
	    u8 default_value = 0, u8 min = 0, u8 max = 255,
	    ParameterFormatter formatter = format_decimal) -> bool
	{
		if (m_frozen || short_name.is_empty() || short_name.size() > 3
		    || min > default_value || default_value > max || !formatter)
			return false;

		for (usize i { 0 }; i < short_name.size(); ++i) {
			char c { short_name.data()[i] };
			if (!((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')))
				return false;
		}

		for (auto const &definition : m_definitions.iter())
			if (definition.short_name.view() == short_name)
				return false;
		m_names.push(CL::String(name));
		m_definitions.push(ParameterDefinition { CL::FixedString<3>(short_name),
		    m_names.last().view(), default_value, min, max, formatter });

		return true;
	}

	auto definitions() -> CL::Span<ParameterDefinition const>
	{
		m_frozen = true;

		return CL::Span<ParameterDefinition const>(
		    m_definitions.data(), m_definitions.size());
	}

private:
	bool m_frozen { };
	CL::ArrayList<CL::String> m_names;
	CL::ArrayList<ParameterDefinition> m_definitions;
};

class ParameterStore {
public:
	void reset(CL::Span<ParameterDefinition const> definitions)
	{
		m_definitions = definitions;
		m_values.clear();
		(void)m_values.reserve(definitions.size());

		for (auto const &definition : definitions.iter()) {
			if (definition.min > definition.default_value
			    || definition.default_value > definition.max
			    || !definition.format)
				CL::panic("Invalid parameter definition");
			m_values.push(definition.default_value);
		}
	}

	auto size() const -> usize { return m_values.size(); }

	auto definition(usize index) const -> ParameterDefinition const &
	{
		return m_definitions[index];
	}

	auto get(usize index) const -> u8 { return m_values[index]; }

	void set(usize index, u8 value)
	{
		auto const &definition { m_definitions[index] };
		m_values[index]
		    = CL::Math::clamp(value, definition.min, definition.max);
	}

	void reset_value(usize index)
	{
		m_values[index] = definition(index).default_value;
	}

private:
	// The registered instrument type owns these definitions for the lifetime
	// of every store using them.
	CL::Span<ParameterDefinition const> m_definitions;
	CL::ArrayList<u8> m_values;
};

// A voice is independent per playing track and may retain resources across
// notes.
struct InstrumentFrame {
	float left { }, right { };
	u8 filter { }, cutoff { 255 }, resonance { };
	u8 dry { 255 }, chorus { }, delay { }, reverb { };
};

struct InstrumentVoice {
	virtual ~InstrumentVoice() = default;
	virtual auto trigger(ParameterStore const &, SampleData const *sample,
	    u8 note, u32 rate) -> bool = 0;
	// Retune the existing voice without restarting its phase or sample
	// position.
	virtual void set_note(ParameterStore const &, u8, u32) = 0;
	virtual auto render(ParameterStore const &, u32 rate, InstrumentFrame &)
	    -> bool = 0;
};

class WaveSynthVoice final : public InstrumentVoice {
public:
	auto trigger(ParameterStore const &p, SampleData const *, u8 note, u32 rate)
	    -> bool override
	{
		set_note(p, note, rate);
		return true;
	}

	void set_note(ParameterStore const &, u8 note, u32 rate) override
	{
		m_note = note;
		m_rate = rate;
		m_step = 440.0 * CL::Math::pow(2.0, (int(note) - 69) / 12.0) / rate;
	}

	auto render(ParameterStore const &p, u32 rate, InstrumentFrame &out)
	    -> bool override
	{
		if (rate != m_rate)
			set_note(p, m_note, rate);
		int const size { (int(p.get(1)) + 1) * 4 };
		int const shape { p.get(0) };
		if (size != m_size || shape != m_shape || p.get(9) != m_mult
		    || p.get(10) != m_warp || p.get(11) != m_scan
		    || p.get(12) != m_mirror) {
			m_size = size;
			m_shape = shape;
			m_mult = p.get(9);
			m_warp = p.get(10);
			m_scan = p.get(11);
			m_mirror = p.get(12);
			u32 noise { 0xace1u };

			for (int i { 0 }; i < size; ++i) {
				double phase {
					double(i) / size * (1 + m_mult) + m_scan / 256.0,
				};
				phase -= CL::Math::floor(phase);
				phase = CL::Math::pow(
				    phase, CL::Math::pow(2.0, (int(m_warp) - 128) / 64.0));
				if (m_mirror)
					phase = 1.0 - CL::Math::abs(2.0 * phase - 1.0);
				float value { };
				if (shape < 4) {
					constexpr double widths[] { .125, .25, .5, .75 };
					value = phase < widths[shape] ? 1.f : -1.f;
				} else if (shape == 4)
					value = float(phase * 2 - 1);
				else if (shape == 5)
					value = float(1 - 4 * CL::Math::abs(phase - .5));
				else if (shape == 6)
					value = float(CL::Math::sin(phase * 6.283185307179586));
				else {
					noise = (noise >> 1) ^ ((0u - (noise & 1u)) & 0xb400u);
					value = (noise & 1u) ? 1.f : -1.f;
				}

				m_wave[i] = static_cast<i8>(value * 127.f);
			}
		}

		float value { m_wave[static_cast<int>(m_phase * size)] / 127.f };
		if (shape == 8) {
			m_noise = (m_noise >> 1) ^ ((0u - (m_noise & 1u)) & 0xb400u);
			value = (m_noise & 1u) ? 1.f : -1.f;
		}

		m_phase += m_step;
		m_phase -= CL::Math::floor(m_phase);
		value = CL::Math::clamp(value * (1.f + p.get(13) / 32.f), -1.f, 1.f);
		float const pan { p.get(14) / 255.f };
		out = { value * CL::Math::min(1.f, 2.f * (1.f - pan)),
			value * CL::Math::min(1.f, 2.f * pan), p.get(2), p.get(3), p.get(4),
			p.get(5), p.get(6), p.get(7), p.get(8) };
		return true;
	}

private:
	u8 m_note { };
	u32 m_rate { }, m_noise { 0xace1u };
	double m_phase { }, m_step { };
	int m_size { }, m_shape { -1 }, m_mult { }, m_warp { }, m_scan { },
	    m_mirror { };
	i8 m_wave[1024] { };
};

class SamplerVoice final : public InstrumentVoice {
public:
	auto trigger(ParameterStore const &p, SampleData const *sample, u8 note,
	    u32 rate) -> bool override
	{
		m_sample = sample;
		if (!m_sample || !m_sample->size())
			return false;

		unsigned const slices { p.get(0) };
		usize const total { m_sample->size() };
		usize const slice {
			static_cast<usize>(slices ? unsigned(note) % slices : 0),
		};
		usize const region_start { slices ? total * slice / slices : 0 };
		usize const region_end { slices ? total * (slice + 1) / slices
			                            : total };
		usize const span { region_end - region_start };
		m_start = region_start + span * p.get(11) / 256;
		m_end = m_start
		    + (region_end - m_start) * (unsigned(p.get(12)) + 1) / 256;
		m_loop = m_start + (m_end - m_start) * p.get(13) / 256;
		if (m_end <= m_start)
			return false;

		unsigned const mode { p.get(1) };
		m_position
		    = (mode == 1 || mode == 3) ? double(m_end - 1) : double(m_start);
		m_trigger_note = note;
		m_reverse = mode == 1 || mode == 3;
		m_mode = mode;
		m_size = total;
		m_generation = m_sample->generation;
		set_note(p, note, rate);
		m_degrade_counter = 0;
		m_held[0] = m_held[1] = 0;

		return true;
	}

	void set_note(ParameterStore const &p, u8 note, u32 rate) override
	{
		int const detune { p.get(2) };
		double const semitones {
			(p.get(0) ? int(note) - int(m_trigger_note) : int(note) - 60)
			    + (detune - 128) / 16.0,
		};
		m_step = (double(m_sample->sample_rate) / rate)
		    * CL::Math::pow(2.0, semitones / 12.0);
		if (m_reverse)
			m_step = -m_step;
	}

	auto render(ParameterStore const &p, u32, InstrumentFrame &out)
	    -> bool override
	{
		if (!m_sample || m_sample->generation != m_generation
		    || m_sample->size() != m_size || m_end <= m_start)
			return false;

		int const degrade { p.get(3) };
		if (m_degrade_counter == 0) {
			usize const index {
				CL::Math::clamp<usize>(usize(m_position), m_start, m_end - 1),
			};
			usize const next { CL::Math::min(index + 1, m_end - 1) };
			float const fraction { degrade ? 0.f : float(m_position - index) };

			for (int ch { 0 }; ch < 2; ++ch)
				m_held[ch] = m_sample->frames[index * 2 + ch] * (1 - fraction)
				    + m_sample->frames[next * 2 + ch] * fraction;
		}

		m_degrade_counter = (m_degrade_counter + 1) % (unsigned(degrade) + 1);
		out = { m_held[0], m_held[1], p.get(4), p.get(5), p.get(6), p.get(7),
			p.get(8), p.get(9), p.get(10) };
		m_position += m_step;
		if (m_position < double(m_reverse && m_mode >= 2 ? m_loop : m_start)
		    || m_position >= double(m_end)
		    || (m_mode == 4 && m_position > double(m_end - 1))) {
			if (m_mode < 2)
				return false;

			double const span { double(m_end - m_loop) };
			if (m_mode == 4 && span > 1) {
				double const width { span - 1 };
				double phase {
					CL::Math::fmod(
					    CL::Math::fmod(m_position - m_loop, 2 * width)
					        + 2 * width,
					    2 * width),
				};
				bool const reflected { phase > width };
				m_position = m_loop + (reflected ? 2 * width - phase : phase);
				if (reflected) {
					m_reverse = !m_reverse;
					m_step = -m_step;
				}
			} else {
				m_position = double(m_loop)
				    + CL::Math::fmod(
				        CL::Math::fmod(m_position - double(m_loop), span)
				            + span,
				        span);
			}
		}

		return true;
	}

private:
	SampleData const *m_sample { };
	double m_position { }, m_step { };
	usize m_start { }, m_end { }, m_loop { }, m_size { };
	unsigned m_mode { };
	u64 m_generation { };
	u8 m_trigger_note { };
	bool m_reverse { };
	unsigned m_degrade_counter { };
	float m_held[2] { };
};

struct SF2SynthVoice final : InstrumentVoice {
	~SF2SynthVoice() override
	{
		if (m_font)
			tsf_close(m_font);
	}

	auto trigger(ParameterStore const &p, SampleData const *sample, u8 note,
	    u32 rate) -> bool override
	{
		if (!sample || sample->soundfont.is_empty())
			return false;
		if (!m_font || m_sample != sample
		    || m_generation != sample->generation) {
			if (m_font)
				tsf_close(m_font);
			m_font = tsf_load_memory(sample->soundfont.data(),
			    static_cast<int>(sample->soundfont.size()));
			m_sample = sample;
			m_generation = sample->generation;
		}
		if (!m_font)
			return false;
		tsf_reset(m_font);
		tsf_set_output(m_font, TSF_STEREO_INTERLEAVED, rate, 0.f);
		if (p.get(0) >= tsf_get_presetcount(m_font)
		    || !tsf_channel_set_presetindex(m_font, 0, p.get(0)))
			return false;
		m_note = note;
		m_rate = rate;
		return tsf_channel_note_on(m_font, 0, note, 1.f) != 0;
	}

	void set_note(ParameterStore const &, u8 note, u32 rate) override
	{
		if (m_font) {
			if (rate != m_rate) {
				tsf_set_output(m_font, TSF_STEREO_INTERLEAVED, rate, 0.f);
				m_rate = rate;
			}
			tsf_channel_set_tuning(m_font, 0, int(note) - int(m_note));
		}
	}

	auto render(ParameterStore const &p, u32 rate, InstrumentFrame &out)
	    -> bool override
	{
		if (!m_font || !m_sample || m_sample->generation != m_generation)
			return false;
		if (rate != m_rate) {
			tsf_set_output(m_font, TSF_STEREO_INTERLEAVED, rate, 0.f);
			m_rate = rate;
		}
		float samples[2] { };
		tsf_render_float(m_font, samples, 1, 0);
		out = { samples[0], samples[1], p.get(1), p.get(2), p.get(3), p.get(4),
			p.get(5), p.get(6), p.get(7) };
		return tsf_active_voice_count(m_font) != 0;
	}

	tsf *m_font { };
	SampleData const *m_sample { };
	u64 m_generation { };
	u32 m_rate { };
	u8 m_note { };
};

struct InstrumentEditor {
	virtual ~InstrumentEditor() = default;
	virtual void parameter_header(usize index) = 0;
	virtual void sample_file_header() = 0;
	virtual void parameter_columns(usize first) = 0;
	// The editor calls the type twice: first to collect layout, then to draw.
	virtual auto drawing() const -> bool = 0;
	virtual auto value(usize index) const -> u8 = 0;
	virtual void text(CL::StringView text, float x, float y) = 0;
	virtual void bar(u8 value, u8 min, u8 max, float x, float y, float width)
	    = 0;
};

struct InstrumentType {
	CL::FixedString<12> name;
	CL::Span<ParameterDefinition const> parameters;
	void (*edit)(InstrumentEditor &);
	CL::Box<InstrumentVoice> (*create_voice)();
};

class InstrumentRegistry {
public:
	auto register_type(InstrumentType type) -> usize
	{
		m_types.push(type);

		return m_types.size() - 1;
	}

	template<typename T>
	requires requires(InstrumentEditor &editor) {
		{ T::name() } -> CL::SameAs<CL::FixedString<12>>;
		{ T::parameters() } -> CL::SameAs<CL::Span<ParameterDefinition const>>;
		T::edit(editor);
		{ T::create_voice() } -> CL::SameAs<CL::Box<InstrumentVoice>>;
	} auto register_type() -> usize
	{
		return register_type(
		    { T::name(), T::parameters(), &T::edit, &T::create_voice });
	}

	auto size() const -> usize { return m_types.size(); }

	auto operator[](usize index) const -> InstrumentType const &
	{
		return m_types[index];
	}

private:
	CL::ArrayList<InstrumentType> m_types;
};

namespace InstrumentParameters {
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

struct WaveSynth {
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

struct SF2Synth {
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

inline void register_builtin_instruments(InstrumentRegistry &registry)
{
	registry.register_type<WaveSynth>();
	registry.register_type<Sampler>();
	registry.register_type<SF2Synth>();
}

} // namespace HexKit

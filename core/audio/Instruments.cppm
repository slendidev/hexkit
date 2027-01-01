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
		++m_revision;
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
		auto const next { CL::Math::clamp(
			value, definition.min, definition.max) };
		if (m_values[index] != next) {
			m_values[index] = next;
			++m_revision;
		}
	}

	void reset_value(usize index)
	{
		set(index, definition(index).default_value);
	}

	auto revision() const -> u64 { return m_revision; }

private:
	// The registered instrument type owns these definitions for the lifetime
	// of every store using them.
	CL::Span<ParameterDefinition const> m_definitions;
	CL::ArrayList<u8> m_values;
	u64 m_revision { };
};

// A voice is independent per playing track and may retain resources across
// notes.
struct InstrumentFrame {
	float left { }, right { };
	u8 filter { }, cutoff { 255 }, resonance { };
	u8 dry { 255 }, chorus { }, delay { }, reverb { };
};

inline constexpr u8 instrument_parameter_modulation_base { 11 };
inline constexpr u8 instrument_parameter_modulation_limit { 202 };

struct InstrumentVoice {
	virtual ~InstrumentVoice() = default;
	virtual auto trigger(ParameterStore const &, SampleData const *sample,
	    u8 note, u32 rate) -> bool = 0;
	// Retune the existing voice without restarting its phase or sample
	// position.
	virtual void set_note(ParameterStore const &, u8, u32) = 0;
	// Returns true when the voice will render its own release tail.
	virtual auto release() -> bool { return false; }
	virtual void set_parameter_modulation(u8 const *, float const *) { }
	virtual void set_parameter_automation(u8, u8) { }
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

// Constructed before playback, so waveform lookup requires no lazy
// initialization or locking in the audio callback.
struct MatrixFMSineTable {
	static constexpr int size { 2048 };
	float samples[size + 1] { };

	MatrixFMSineTable()
	{
		for (int i { }; i <= size; ++i)
			samples[i] = float(CL::Math::sin(i * (6.283185307179586 / size)));
	}

	auto sample(double phase) const -> float
	{
		double const position { phase * size };
		int const index { int(position) };
		float const fraction { float(position - index) };
		return samples[index]
		    + (samples[index + 1] - samples[index]) * fraction;
	}
};

inline MatrixFMSineTable const matrix_fm_sine;

// Matrix entries are source-major. Edges that point backwards in the
// compiled order use the previous sample, making cyclic routes deterministic.
struct MatrixFMVoice final : InstrumentVoice {
	static constexpr int operator_count { 6 };
	static constexpr int operator_base { 10 };
	static constexpr int operator_stride { 8 };
	static constexpr int matrix_base { operator_base
		+ operator_count * operator_stride };
	static constexpr int envelope_base { matrix_base
		+ operator_count * operator_count };
	static constexpr int reset_base { envelope_base + operator_count * 4 };
	static constexpr int dx_envelope_base { reset_base + operator_count };
	static constexpr int dx_mode_index { dx_envelope_base
		+ operator_count * 8 };
	static constexpr int dx_frequency_base { dx_mode_index + 1 };
	static constexpr int quality_index { dx_frequency_base
		+ operator_count * 3 };
	static constexpr int parameter_count { quality_index + 1 };

	enum class EnvelopeStage : u8 {
		Attack,
		Decay,
		Sustain,
		Release,
		Dx1,
		Dx2,
		Dx3,
		DxSustain,
		DxRelease,
		DxReleaseHold,
		Done,
	};

	auto trigger(ParameterStore const &p, SampleData const *, u8 note, u32 rate)
	    -> bool override
	{
		m_dx_mode = p.get(dx_mode_index) != 0;
		m_modern = !m_dx_mode && p.get(quality_index) != 0;
		for (auto &sample : m_decimation)
			sample = 0;
		m_decimation_pos = 0;
		for (int op { }; op < operator_count; ++op) {
			if (p.get(reset_base + op))
				m_phase[op] = 0;
			m_previous[op] = 0;
			m_envelope[op] = 0;
			m_stage[op]
			    = m_dx_mode ? EnvelopeStage::Dx1 : EnvelopeStage::Attack;
		}
		m_released = false;
		for (auto &set : m_automation_set)
			set = false;
		for (int slot { }; slot < 4; ++slot) {
			m_mod_target[slot] = 255;
			m_mod_value[slot] = 0;
			m_mod_smoothed[slot] = 0;
		}
		m_first_frame = true;
		m_noise = 0xace1u;
		set_note(p, note, rate);
		return true;
	}

	void set_note(ParameterStore const &, u8 note, u32 rate) override
	{
		m_note = note;
		m_rate = rate;
		m_frequency = 440.0 * CL::Math::pow(2.0, (int(note) - 69) / 12.0);
		m_dirty = true;
	}

	auto release() -> bool override
	{
		m_released = true;
		for (int op { }; op < operator_count; ++op) {
			m_release_level[op] = m_envelope[op];
			m_stage[op]
			    = m_dx_mode ? EnvelopeStage::DxRelease : EnvelopeStage::Release;
		}
		return true;
	}

	void set_parameter_modulation(
	    u8 const *targets, float const *values) override
	{
		for (int slot { }; slot < 4; ++slot) {
			u8 const target { targets[slot] };
			float const value { values[slot] };
			if (target != m_mod_target[slot]) {
				m_mod_target[slot] = target;
				m_mod_smoothed[slot] = 0;
				m_dirty = true;
			}
			if (value != m_mod_value[slot]) {
				m_mod_value[slot] = value;
				m_dirty = true;
			}
		}
	}

	void set_parameter_automation(u8 index, u8 value) override
	{
		if (index >= parameter_count)
			return;
		if (!m_automation_set[index] || m_automation[index] != value) {
			m_automation_set[index] = true;
			m_automation[index] = value;
			m_dirty = true;
		}
	}

	auto parameter(
	    ParameterStore const &p, int index, bool target = false) const -> float
	{
		float value { float(
			m_automation_set[index] ? m_automation[index] : p.get(index)) };
		for (int slot { }; slot < 4; ++slot)
			if (m_mod_target[slot] == index)
				value += 255.f
				    * (target ? m_mod_value[slot] : m_mod_smoothed[slot]);
		auto const &definition { p.definition(index) };
		return CL::Math::clamp(
		    value, float(definition.min), float(definition.max));
	}

	auto render(ParameterStore const &p, u32 rate, InstrumentFrame &out)
	    -> bool override
	{
		if (rate == 0)
			return false;
		if (rate != m_rate)
			set_note(p, m_note, rate);

		int const count { int(parameter(p, 0)) };
		float const smoothing { CL::Math::min(1.f, 500.f / rate) };
		for (int slot { }; slot < 4; ++slot) {
			if (m_first_frame)
				m_mod_smoothed[slot] = m_mod_value[slot];
			else
				m_mod_smoothed[slot]
				    += (m_mod_value[slot] - m_mod_smoothed[slot]) * smoothing;
		}
		if (m_revision != p.revision() || m_dirty || count != m_count) {
			u64 topology { };
			for (int source { }; source < count; ++source)
				for (int dest { }; dest < count; ++dest)
					if (parameter(p,
					        matrix_base + source * operator_count + dest, true)
					        > 0
					    || is_modulated(
					        matrix_base + source * operator_count + dest))
						topology |= u64 { 1 }
						    << (source * operator_count + dest);
			if (topology != m_topology || count != m_count)
				compile(topology, count);

			for (int op { }; op < count; ++op) {
				int const base { operator_base + op * operator_stride };
				double frequency { };
				if (m_dx_mode) {
					int const dx_frequency { dx_frequency_base + op * 3 };
					auto const coarse { int(parameter(p, dx_frequency, true)) };
					double const fine { parameter(p, dx_frequency + 1, true)
						/ 100.0 };
					double const detune { (parameter(p, dx_frequency + 2, true)
						                      - 7)
						* 2.0 / 1200.0 };
					if (parameter(p, base + 7, true) >= .5f)
						frequency = CL::Math::pow(10.0, coarse % 4 + fine);
					else
						frequency = m_frequency * (coarse ? coarse : .5)
						    * (1.0 + fine);
					frequency *= CL::Math::pow(2.0, detune);
				} else {
					double const raw { parameter(p, base + 1, true) };
					double const coarse {
						m_modern && raw < 1 ? .5 : CL::Math::max(1.0, raw)
					};
					double const fine { (parameter(p, base + 2, true) - 128)
						/ 1200.0 };
					frequency = (parameter(p, base + 7, true) >= .5f
					                    ? (m_modern ? raw * 16.0 + 1.0 : coarse)
					                    : m_frequency * coarse)
					    * CL::Math::pow(2.0, fine);
				}
				m_target_step[op]
				    = CL::Math::min(frequency / rate, m_modern ? 1.8 : .5);
				if (m_first_frame)
					m_step[op] = m_target_step[op];

				int const envelope { envelope_base + op * 4 };
				auto increment = [rate](u8 value) {
					if (!value)
						return 1.f;
					double const seconds { .001
						+ 8.0 * value * value / (255.0 * 255.0) };
					return float(1.0 / (seconds * rate));
				};
				m_attack_increment[op]
				    = increment(static_cast<u8>(parameter(p, envelope, true)));
				m_decay_increment[op] = increment(
				    static_cast<u8>(parameter(p, envelope + 1, true)));
				m_sustain[op] = parameter(p, envelope + 2, true) / 255.f;
				m_release_increment[op] = increment(
				    static_cast<u8>(parameter(p, envelope + 3, true)));

				if (m_dx_mode) {
					int const dx_envelope { dx_envelope_base + op * 8 };
					for (int segment { }; segment < 4; ++segment) {
						double const dx_rate { parameter(
							p, dx_envelope + segment, true) };
						double const seconds { .002
							* CL::Math::pow(2.0, (99.0 - dx_rate) / 8.0) };
						m_dx_increment[op][segment]
						    = float(1.0 / (seconds * rate));
						double const level { parameter(
							p, dx_envelope + 4 + segment, true) };
						m_dx_level[op][segment] = level <= 0
						    ? 0.f
						    : float(CL::Math::pow(10.0, (level - 99.0) * .024));
					}
				}
			}
			m_revision = p.revision();
			m_dirty = false;
		}

		float sample_sum { };
		int const substeps { m_modern ? 4 : 1 };
		for (int sub { }; sub < substeps; ++sub) {
			float current[operator_count] { };
			float mixed { };
			float carriers { };
			for (int order { }; order < count; ++order) {
				int const op { m_order[order] };
				int const base { operator_base + op * operator_stride };
				double modulation { };
				for (int edge { }; edge < m_edge_count[op]; ++edge) {
					int const source { m_edges[op][edge] };
					auto const depth { parameter(
						p, matrix_base + source * operator_count + op) };
					if (depth)
						modulation
						    += (m_position[source] < order ? current[source]
						                                   : m_previous[source])
						    * (m_modern ? (depth / 255.0) * (depth / 255.0)
						                * (source == op ? .5 : 2.0)
						                : depth / 64.0);
				}
				double phase { m_phase[op] + parameter(p, base + 5) / 256.0
					+ modulation };
				phase -= CL::Math::floor(phase);
				float value { };
				switch (static_cast<int>(parameter(p, base))) {
				case 0:
					value = matrix_fm_sine.sample(phase);
					break;
				case 1:
					value = float(1.0 - 4.0 * CL::Math::abs(phase - .5));
					break;
				case 2:
					value = float(phase * 2.0 - 1.0);
					break;
				case 3:
					value = phase < .5 ? 1.f : -1.f;
					break;
				case 4:
					value = phase < parameter(p, base + 6) / 255.0 ? 1.f : -1.f;
					break;
				default:
					m_noise
					    = (m_noise >> 1) ^ ((0u - (m_noise & 1u)) & 0xb400u);
					value = (m_noise & 1u) ? 1.f : -1.f;
					break;
				}
				if (sub == 0)
					advance_envelope(op);
				float const level { parameter(p, base + 3) / 255.f };
				// Keep the HQ modulation response independent of audible
				// output.
				float const signal { value * m_envelope[op] };
				current[op] = signal * (m_modern ? level * level : level);
				float const carrier { parameter(p, base + 4) / 255.f };
				mixed += (m_modern ? signal * level : current[op]) * carrier;
				// Disabled HQ operators should not attenuate audible carriers.
				if (!m_modern || level > 0.f)
					carriers += m_modern ? carrier * carrier : carrier;
				if (sub == 0)
					m_step[op] += (m_target_step[op] - m_step[op]) * smoothing;
				m_phase[op] += m_step[op] / substeps;
				m_phase[op] -= CL::Math::floor(m_phase[op]);
			}
			for (int i { }; i < operator_count; ++i)
				m_previous[i] = current[i];
			// HQ uses equal-power summing rather than averaging parallel
			// carriers.
			float const divisor { m_modern
				    ? float(CL::Math::pow(CL::Math::max(1.f, carriers), .5f))
				    : CL::Math::max(1.f, carriers) };
			float const sub_sample { mixed / divisor };
			if (m_modern) {
				m_decimation[m_decimation_pos] = sub_sample;
				m_decimation_pos = (m_decimation_pos + 1) % 31;
			} else
				sample_sum = sub_sample;
		}
		if (m_modern) {
			// Windowed-sinc low-pass before decimation to the output rate.
			constexpr float taps[31] { -0.000770133f, 0.000383365f,
				0.002198099f, 0.004440258f, 0.005553126f, 0.003046943f,
				-0.004762811f, -0.016513275f, -0.026602916f, -0.026360666f,
				-0.007662552f, 0.032477216f, 0.088754594f, 0.147911824f,
				0.192986642f, 0.209840571f, 0.192986642f, 0.147911824f,
				0.088754594f, 0.032477216f, -0.007662552f, -0.026360666f,
				-0.026602916f, -0.016513275f, -0.004762811f, 0.003046943f,
				0.005553126f, 0.004440258f, 0.002198099f, 0.000383365f,
				-0.000770133f };
			for (int i { }; i < 31; ++i)
				sample_sum
				    += taps[i] * m_decimation[(m_decimation_pos + i) % 31];
		}
		float const sample { sample_sum * (parameter(p, 1) / 255.f) };
		float const pan { parameter(p, 2) / 255.f };
		out = { sample * CL::Math::min(1.f, 2.f * (1.f - pan)),
			sample * CL::Math::min(1.f, 2.f * pan),
			static_cast<u8>(parameter(p, 3)), static_cast<u8>(parameter(p, 4)),
			static_cast<u8>(parameter(p, 5)), static_cast<u8>(parameter(p, 6)),
			static_cast<u8>(parameter(p, 7)), static_cast<u8>(parameter(p, 8)),
			static_cast<u8>(parameter(p, 9)) };
		m_first_frame = false;
		if (m_released) {
			for (int op { }; op < count; ++op)
				if (m_stage[op] != EnvelopeStage::Done)
					return true;
			return false;
		}
		return true;
	}

	auto is_modulated(int parameter) const -> bool
	{
		for (auto const target : m_mod_target)
			if (target == parameter)
				return true;
		return false;
	}

	void advance_envelope(int op)
	{
		auto &level { m_envelope[op] };
		auto &stage { m_stage[op] };
		float const sustain { m_sustain[op] };
		if (stage == EnvelopeStage::Attack) {
			level = CL::Math::min(1.f, level + m_attack_increment[op]);
			if (level >= 1.f)
				stage = EnvelopeStage::Decay;
		} else if (stage == EnvelopeStage::Decay) {
			level = CL::Math::max(
			    sustain, level - (1.f - sustain) * m_decay_increment[op]);
			if (level <= sustain)
				stage = EnvelopeStage::Sustain;
		} else if (stage == EnvelopeStage::Sustain) {
			level = sustain;
		} else if (stage == EnvelopeStage::Release) {
			level = CL::Math::max(
			    0.f, level - m_release_level[op] * m_release_increment[op]);
			if (level <= 0.f)
				stage = EnvelopeStage::Done;
		} else if (stage == EnvelopeStage::Dx1 || stage == EnvelopeStage::Dx2
		    || stage == EnvelopeStage::Dx3
		    || stage == EnvelopeStage::DxRelease) {
			int const segment { stage == EnvelopeStage::DxRelease
				    ? 3
				    : int(stage) - int(EnvelopeStage::Dx1) };
			float const target { m_dx_level[op][segment] };
			float const step { m_dx_increment[op][segment] };
			if (level < target)
				level = CL::Math::min(target, level + step);
			else
				level = CL::Math::max(target, level - step);
			if (level == target) {
				if (segment < 2)
					stage = static_cast<EnvelopeStage>(int(stage) + 1);
				else if (segment == 2)
					stage = EnvelopeStage::DxSustain;
				else
					stage = target > 0 ? EnvelopeStage::DxReleaseHold
					                   : EnvelopeStage::Done;
			}
		}
	}

	void compile(u64 topology, int count)
	{
		m_topology = topology;
		m_count = count;
		for (int dest { }; dest < operator_count; ++dest) {
			m_edge_count[dest] = 0;
			for (int source { }; source < count; ++source)
				if (dest < count
				    && (topology
				        & (u64 { 1 } << (source * operator_count + dest))))
					m_edges[dest][m_edge_count[dest]++] = source;
		}

		// Collapse strongly connected components before ordering. This keeps
		// every edge between components current-sample, even when a cycle
		// feeds an operator with a lower index.
		bool reach[operator_count][operator_count] { };
		for (int source { }; source < count; ++source) {
			reach[source][source] = true;
			for (int dest { }; dest < count; ++dest)
				reach[source][dest]
				    |= (topology
				           & (u64 { 1 } << (source * operator_count + dest)))
				    != 0;
		}
		for (int via { }; via < count; ++via)
			for (int source { }; source < count; ++source)
				for (int dest { }; dest < count; ++dest)
					reach[source][dest]
					    |= reach[source][via] && reach[via][dest];

		bool used[operator_count] { };
		int position { };
		while (position < count) {
			int selected { -1 };
			for (int op { }; op < count; ++op) {
				if (used[op])
					continue;
				bool incoming { false };
				for (int source { }; source < count; ++source)
					if (!used[source] && reach[source][op]
					    && !reach[op][source])
						incoming = true;
				if (!incoming) {
					selected = op;
					break;
				}
			}
			for (int op { }; op < count; ++op) {
				if (!used[op] && reach[selected][op] && reach[op][selected]) {
					used[op] = true;
					m_order[position] = op;
					m_position[op] = position++;
				}
			}
		}
	}

	float m_decimation[31] { };
	int m_decimation_pos { };
	double m_phase[operator_count] { }, m_step[operator_count] { },
	    m_target_step[operator_count] { }, m_frequency { };
	float m_previous[operator_count] { }, m_envelope[operator_count] { },
	    m_release_level[operator_count] { },
	    m_attack_increment[operator_count] { },
	    m_decay_increment[operator_count] { }, m_sustain[operator_count] { },
	    m_release_increment[operator_count] { };
	float m_dx_level[operator_count][4] { },
	    m_dx_increment[operator_count][4] { };
	EnvelopeStage m_stage[operator_count] { };
	int m_order[operator_count] { }, m_position[operator_count] { },
	    m_edges[operator_count][operator_count] { },
	    m_edge_count[operator_count] { }, m_count { -1 };
	u64 m_topology { }, m_revision { };
	u8 m_automation[parameter_count] { };
	bool m_automation_set[parameter_count] { };
	u8 m_mod_target[4] { 255, 255, 255, 255 };
	float m_mod_value[4] { }, m_mod_smoothed[4] { };
	bool m_dirty { true }, m_released { }, m_first_frame { true },
	    m_dx_mode { }, m_modern { };
	u32 m_rate { }, m_noise { 0xace1u };
	u8 m_note { };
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
			close_soundfont(m_font);
	}

	auto trigger(ParameterStore const &p, SampleData const *sample, u8 note,
	    u32 rate) -> bool override
	{
		if (!sample || !sample->soundfont.get())
			return false;
		if (!m_font || m_sample != sample
		    || m_generation != sample->generation) {
			if (m_font)
				close_soundfont(m_font);
			m_font = copy_soundfont(sample->soundfont->font);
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

enum class EditorCellStyle { Normal, Matrix, Feedback };

struct InstrumentEditor {
	virtual ~InstrumentEditor() = default;
	virtual void parameter_header(usize index) = 0;
	virtual void sample_file_header() = 0;
	virtual void parameter_columns(usize first) = 0;
	virtual void tracker_label(int row, int x, CL::StringView text) = 0;
	virtual void tracker_region(int first_row, int last_row) = 0;
	virtual void tracker_parameter_automation() = 0;
	virtual auto tracker_page() const -> int { return 0; }
	virtual void tracker_fixed_grid() { }
	virtual void tracker_parameter(int row, int column, int x, usize index,
	    ParameterFormatter formatter = nullptr,
	    EditorCellStyle style = EditorCellStyle::Normal) = 0;
	virtual void tracker_choice(int row, int column, int x, u8 value,
	    u8 maximum, ParameterFormatter formatter,
	    void (*apply)(ParameterStore &, u8)) = 0;

	// Generic column layouts may add custom drawing in a second pass.
	virtual auto drawing() const -> bool = 0;
	virtual auto value(usize index) const -> u8 = 0;
	virtual void text(CL::StringView text, float x, float y) = 0;
	virtual void bar(u8 value, u8 min, u8 max, float x, float y, float width)
	    = 0;
};

struct InstrumentImport {
	CL::StringView title, extension, description;
	unsigned max_index { };
	bool (*load)(
	    CL::PathView, unsigned, ParameterStore &, CL::FixedString<12> &) { };
};

struct InstrumentType {
	CL::FixedString<12> name;
	CL::Span<ParameterDefinition const> parameters;
	void (*edit)(InstrumentEditor &);
	CL::Box<InstrumentVoice> (*create_voice)();
	InstrumentImport importer { };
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

	void set_importer(usize index, InstrumentImport importer)
	{
		m_types[index].importer = importer;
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

inline ParameterDefinition const matrixfm[] {
	{ "OPS", "Active operators", 2, 1, 6 },
	{ "VOL", "Volume", 192 },
	{ "PAN", "Pan", 128 },
	{ "FLT", "Filter", 5, 0, 5, format_filter },
	{ "CUT", "Cutoff", 255 },
	{ "RES", "Resonance" },
	{ "DRY", "Dry volume", 255 },
	{ "CHO", "Chorus send" },
	{ "DEL", "Delay send" },
	{ "REV", "Reverb send" },
	{ "1W", "Operator 1 Waveform", 0, 0, 5 },
	{ "1C", "Operator 1 Coarse", 1, 0, 255 },
	{ "1F", "Operator 1 Fine cents", 128, 0, 255 },
	{ "1L", "Operator 1 Level", 255, 0, 255 },
	{ "1O", "Operator 1 Carrier output", 255, 0, 255 },
	{ "1P", "Operator 1 Phase offset", 0, 0, 255 },
	{ "1D", "Operator 1 Pulse width", 128, 0, 255 },
	{ "1M", "Operator 1 Fixed frequency mode", 0, 0, 1 },
	{ "2W", "Operator 2 Waveform", 0, 0, 5 },
	{ "2C", "Operator 2 Coarse", 1, 0, 255 },
	{ "2F", "Operator 2 Fine cents", 128, 0, 255 },
	{ "2L", "Operator 2 Level", 255, 0, 255 },
	{ "2O", "Operator 2 Carrier output", 0, 0, 255 },
	{ "2P", "Operator 2 Phase offset", 0, 0, 255 },
	{ "2D", "Operator 2 Pulse width", 128, 0, 255 },
	{ "2M", "Operator 2 Fixed frequency mode", 0, 0, 1 },
	{ "3W", "Operator 3 Waveform", 0, 0, 5 },
	{ "3C", "Operator 3 Coarse", 1, 0, 255 },
	{ "3F", "Operator 3 Fine cents", 128, 0, 255 },
	{ "3L", "Operator 3 Level", 255, 0, 255 },
	{ "3O", "Operator 3 Carrier output", 0, 0, 255 },
	{ "3P", "Operator 3 Phase offset", 0, 0, 255 },
	{ "3D", "Operator 3 Pulse width", 128, 0, 255 },
	{ "3M", "Operator 3 Fixed frequency mode", 0, 0, 1 },
	{ "4W", "Operator 4 Waveform", 0, 0, 5 },
	{ "4C", "Operator 4 Coarse", 1, 0, 255 },
	{ "4F", "Operator 4 Fine cents", 128, 0, 255 },
	{ "4L", "Operator 4 Level", 255, 0, 255 },
	{ "4O", "Operator 4 Carrier output", 0, 0, 255 },
	{ "4P", "Operator 4 Phase offset", 0, 0, 255 },
	{ "4D", "Operator 4 Pulse width", 128, 0, 255 },
	{ "4M", "Operator 4 Fixed frequency mode", 0, 0, 1 },
	{ "5W", "Operator 5 Waveform", 0, 0, 5 },
	{ "5C", "Operator 5 Coarse", 1, 0, 255 },
	{ "5F", "Operator 5 Fine cents", 128, 0, 255 },
	{ "5L", "Operator 5 Level", 255, 0, 255 },
	{ "5O", "Operator 5 Carrier output", 0, 0, 255 },
	{ "5P", "Operator 5 Phase offset", 0, 0, 255 },
	{ "5D", "Operator 5 Pulse width", 128, 0, 255 },
	{ "5M", "Operator 5 Fixed frequency mode", 0, 0, 1 },
	{ "6W", "Operator 6 Waveform", 0, 0, 5 },
	{ "6C", "Operator 6 Coarse", 1, 0, 255 },
	{ "6F", "Operator 6 Fine cents", 128, 0, 255 },
	{ "6L", "Operator 6 Level", 255, 0, 255 },
	{ "6O", "Operator 6 Carrier output", 0, 0, 255 },
	{ "6P", "Operator 6 Phase offset", 0, 0, 255 },
	{ "6D", "Operator 6 Pulse width", 128, 0, 255 },
	{ "6M", "Operator 6 Fixed frequency mode", 0, 0, 1 },
	{ "11", "Operator 1 to 1", 0 },
	{ "12", "Operator 1 to 2", 0 },
	{ "13", "Operator 1 to 3", 0 },
	{ "14", "Operator 1 to 4", 0 },
	{ "15", "Operator 1 to 5", 0 },
	{ "16", "Operator 1 to 6", 0 },
	{ "21", "Operator 2 to 1", 64 },
	{ "22", "Operator 2 to 2", 0 },
	{ "23", "Operator 2 to 3", 0 },
	{ "24", "Operator 2 to 4", 0 },
	{ "25", "Operator 2 to 5", 0 },
	{ "26", "Operator 2 to 6", 0 },
	{ "31", "Operator 3 to 1", 0 },
	{ "32", "Operator 3 to 2", 0 },
	{ "33", "Operator 3 to 3", 0 },
	{ "34", "Operator 3 to 4", 0 },
	{ "35", "Operator 3 to 5", 0 },
	{ "36", "Operator 3 to 6", 0 },
	{ "41", "Operator 4 to 1", 0 },
	{ "42", "Operator 4 to 2", 0 },
	{ "43", "Operator 4 to 3", 0 },
	{ "44", "Operator 4 to 4", 0 },
	{ "45", "Operator 4 to 5", 0 },
	{ "46", "Operator 4 to 6", 0 },
	{ "51", "Operator 5 to 1", 0 },
	{ "52", "Operator 5 to 2", 0 },
	{ "53", "Operator 5 to 3", 0 },
	{ "54", "Operator 5 to 4", 0 },
	{ "55", "Operator 5 to 5", 0 },
	{ "56", "Operator 5 to 6", 0 },
	{ "61", "Operator 6 to 1", 0 },
	{ "62", "Operator 6 to 2", 0 },
	{ "63", "Operator 6 to 3", 0 },
	{ "64", "Operator 6 to 4", 0 },
	{ "65", "Operator 6 to 5", 0 },
	{ "66", "Operator 6 to 6", 0 },
	{ "E1A", "Operator 1 envelope Attack", 0 },
	{ "E1D", "Operator 1 envelope Decay", 0 },
	{ "E1S", "Operator 1 envelope Sustain", 255 },
	{ "E1R", "Operator 1 envelope Release", 24 },
	{ "E2A", "Operator 2 envelope Attack", 0 },
	{ "E2D", "Operator 2 envelope Decay", 0 },
	{ "E2S", "Operator 2 envelope Sustain", 255 },
	{ "E2R", "Operator 2 envelope Release", 24 },
	{ "E3A", "Operator 3 envelope Attack", 0 },
	{ "E3D", "Operator 3 envelope Decay", 0 },
	{ "E3S", "Operator 3 envelope Sustain", 255 },
	{ "E3R", "Operator 3 envelope Release", 24 },
	{ "E4A", "Operator 4 envelope Attack", 0 },
	{ "E4D", "Operator 4 envelope Decay", 0 },
	{ "E4S", "Operator 4 envelope Sustain", 255 },
	{ "E4R", "Operator 4 envelope Release", 24 },
	{ "E5A", "Operator 5 envelope Attack", 0 },
	{ "E5D", "Operator 5 envelope Decay", 0 },
	{ "E5S", "Operator 5 envelope Sustain", 255 },
	{ "E5R", "Operator 5 envelope Release", 24 },
	{ "E6A", "Operator 6 envelope Attack", 0 },
	{ "E6D", "Operator 6 envelope Decay", 0 },
	{ "E6S", "Operator 6 envelope Sustain", 255 },
	{ "E6R", "Operator 6 envelope Release", 24 },
	{ "R1", "Operator 1 phase reset", 1, 0, 1 },
	{ "R2", "Operator 2 phase reset", 1, 0, 1 },
	{ "R3", "Operator 3 phase reset", 1, 0, 1 },
	{ "R4", "Operator 4 phase reset", 1, 0, 1 },
	{ "R5", "Operator 5 phase reset", 1, 0, 1 },
	{ "R6", "Operator 6 phase reset", 1, 0, 1 },
	{ "1R1", "Operator 1 DX envelope rate 1", 99, 0, 99 },
	{ "1R2", "Operator 1 DX envelope rate 2", 99, 0, 99 },
	{ "1R3", "Operator 1 DX envelope rate 3", 99, 0, 99 },
	{ "1R4", "Operator 1 DX envelope rate 4", 99, 0, 99 },
	{ "1L1", "Operator 1 DX envelope level 1", 99, 0, 99 },
	{ "1L2", "Operator 1 DX envelope level 2", 99, 0, 99 },
	{ "1L3", "Operator 1 DX envelope level 3", 99, 0, 99 },
	{ "1L4", "Operator 1 DX envelope level 4", 0, 0, 99 },
	{ "2R1", "Operator 2 DX envelope rate 1", 99, 0, 99 },
	{ "2R2", "Operator 2 DX envelope rate 2", 99, 0, 99 },
	{ "2R3", "Operator 2 DX envelope rate 3", 99, 0, 99 },
	{ "2R4", "Operator 2 DX envelope rate 4", 99, 0, 99 },
	{ "2L1", "Operator 2 DX envelope level 1", 99, 0, 99 },
	{ "2L2", "Operator 2 DX envelope level 2", 99, 0, 99 },
	{ "2L3", "Operator 2 DX envelope level 3", 99, 0, 99 },
	{ "2L4", "Operator 2 DX envelope level 4", 0, 0, 99 },
	{ "3R1", "Operator 3 DX envelope rate 1", 99, 0, 99 },
	{ "3R2", "Operator 3 DX envelope rate 2", 99, 0, 99 },
	{ "3R3", "Operator 3 DX envelope rate 3", 99, 0, 99 },
	{ "3R4", "Operator 3 DX envelope rate 4", 99, 0, 99 },
	{ "3L1", "Operator 3 DX envelope level 1", 99, 0, 99 },
	{ "3L2", "Operator 3 DX envelope level 2", 99, 0, 99 },
	{ "3L3", "Operator 3 DX envelope level 3", 99, 0, 99 },
	{ "3L4", "Operator 3 DX envelope level 4", 0, 0, 99 },
	{ "4R1", "Operator 4 DX envelope rate 1", 99, 0, 99 },
	{ "4R2", "Operator 4 DX envelope rate 2", 99, 0, 99 },
	{ "4R3", "Operator 4 DX envelope rate 3", 99, 0, 99 },
	{ "4R4", "Operator 4 DX envelope rate 4", 99, 0, 99 },
	{ "4L1", "Operator 4 DX envelope level 1", 99, 0, 99 },
	{ "4L2", "Operator 4 DX envelope level 2", 99, 0, 99 },
	{ "4L3", "Operator 4 DX envelope level 3", 99, 0, 99 },
	{ "4L4", "Operator 4 DX envelope level 4", 0, 0, 99 },
	{ "5R1", "Operator 5 DX envelope rate 1", 99, 0, 99 },
	{ "5R2", "Operator 5 DX envelope rate 2", 99, 0, 99 },
	{ "5R3", "Operator 5 DX envelope rate 3", 99, 0, 99 },
	{ "5R4", "Operator 5 DX envelope rate 4", 99, 0, 99 },
	{ "5L1", "Operator 5 DX envelope level 1", 99, 0, 99 },
	{ "5L2", "Operator 5 DX envelope level 2", 99, 0, 99 },
	{ "5L3", "Operator 5 DX envelope level 3", 99, 0, 99 },
	{ "5L4", "Operator 5 DX envelope level 4", 0, 0, 99 },
	{ "6R1", "Operator 6 DX envelope rate 1", 99, 0, 99 },
	{ "6R2", "Operator 6 DX envelope rate 2", 99, 0, 99 },
	{ "6R3", "Operator 6 DX envelope rate 3", 99, 0, 99 },
	{ "6R4", "Operator 6 DX envelope rate 4", 99, 0, 99 },
	{ "6L1", "Operator 6 DX envelope level 1", 99, 0, 99 },
	{ "6L2", "Operator 6 DX envelope level 2", 99, 0, 99 },
	{ "6L3", "Operator 6 DX envelope level 3", 99, 0, 99 },
	{ "6L4", "Operator 6 DX envelope level 4", 0, 0, 99 },
	{ "DXM", "DX envelope and frequency mode", 0, 0, 1 },
	{ "1DC", "Operator 1 DX frequency coarse", 1, 0, 31 },
	{ "1DF", "Operator 1 DX frequency fine", 0, 0, 99 },
	{ "1DD", "Operator 1 DX frequency detune", 7, 0, 14 },
	{ "2DC", "Operator 2 DX frequency coarse", 1, 0, 31 },
	{ "2DF", "Operator 2 DX frequency fine", 0, 0, 99 },
	{ "2DD", "Operator 2 DX frequency detune", 7, 0, 14 },
	{ "3DC", "Operator 3 DX frequency coarse", 1, 0, 31 },
	{ "3DF", "Operator 3 DX frequency fine", 0, 0, 99 },
	{ "3DD", "Operator 3 DX frequency detune", 7, 0, 14 },
	{ "4DC", "Operator 4 DX frequency coarse", 1, 0, 31 },
	{ "4DF", "Operator 4 DX frequency fine", 0, 0, 99 },
	{ "4DD", "Operator 4 DX frequency detune", 7, 0, 14 },
	{ "5DC", "Operator 5 DX frequency coarse", 1, 0, 31 },
	{ "5DF", "Operator 5 DX frequency fine", 0, 0, 99 },
	{ "5DD", "Operator 5 DX frequency detune", 7, 0, 14 },
	{ "6DC", "Operator 6 DX frequency coarse", 1, 0, 31 },
	{ "6DF", "Operator 6 DX frequency fine", 0, 0, 99 },
	{ "6DD", "Operator 6 DX frequency detune", 7, 0, 14 },
	{ "HQ", "Modern FM (4x, curved depth, ratio 0=0.5, fixed 1+16x Hz)", 1, 0,
	    1 },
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

struct MatrixFM {
	static auto create_voice() -> CL::Box<InstrumentVoice>
	{
		return CL::Box<MatrixFMVoice>();
	}
	static auto name() -> CL::FixedString<12> { return "MatrixFM"; }
	static auto parameters() -> CL::Span<ParameterDefinition const>
	{
		return CL::Span<ParameterDefinition const>(
		    InstrumentParameters::matrixfm,
		    sizeof(InstrumentParameters::matrixfm)
		        / sizeof(ParameterDefinition));
	}
	static auto waveform(u8 value) -> CL::String
	{
		constexpr char const *names[] {
			"SIN",
			"TRI",
			"SAW",
			"SQR",
			"PUL",
			"NOI",
		};
		return CL::String(names[value < 6 ? value : 0]);
	}

	static auto frequency_mode(u8 value) -> CL::String
	{
		return CL::String(value ? "FIX" : "RAT");
	}

	static auto on_off(u8 value) -> CL::String
	{
		return CL::String(value ? "ON" : "OFF");
	}

	static auto filter_name(u8 value) -> CL::String
	{
		constexpr char const *names[] { "LP", "HP", "BP", "NOT", "LHP", "OFF" };
		return CL::String(names[value < 6 ? value : 5]);
	}

	struct Algorithm {
		char const *edges;
		char const *carriers;
		char const *feedback;
	};

	static auto preset_name(u8 value) -> CL::String
	{
		if (!value)
			return CL::String("CUSTOM");
		if (value == 1)
			return CL::String("2OP FM");
		if (value == 2)
			return CL::String("2OP ADD");
		if (value <= 6)
			return CL::format("4OP {}", value - 2);
		if (value <= 38)
			return CL::format("DX7 {}", value - 6);
		return CL::String("PARALLEL");
	}

	static auto algorithm(u8 number) -> Algorithm
	{
		constexpr Algorithm dx7[] {
			{ "21655443", "13", "66" },
			{ "21655443", "13", "22" },
			{ "32216554", "14", "66" },
			{ "32216554", "14", "46" },
			{ "214365", "135", "66" },
			{ "214365", "135", "56" },
			{ "21435365", "13", "66" },
			{ "21435365", "13", "44" },
			{ "21435365", "13", "22" },
			{ "54643221", "14", "33" },
			{ "54643221", "14", "66" },
			{ "43536321", "13", "22" },
			{ "43536321", "13", "66" },
			{ "21546443", "13", "66" },
			{ "21546443", "13", "22" },
			{ "2131435165", "1", "66" },
			{ "2131435165", "1", "22" },
			{ "2131415465", "1", "33" },
			{ "32216465", "145", "66" },
			{ "31325464", "124", "33" },
			{ "31326465", "1245", "33" },
			{ "21636465", "1345", "66" },
			{ "326465", "1245", "66" },
			{ "636465", "12345", "66" },
			{ "6465", "12345", "66" },
			{ "325464", "124", "66" },
			{ "325464", "124", "33" },
			{ "214354", "136", "55" },
			{ "4365", "1235", "66" },
			{ "4354", "1236", "55" },
			{ "65", "12345", "66" },
			{ "", "123456", "66" },
		};
		constexpr Algorithm four[] {
			{ "433221", "1", "" },
			{ "2143", "13", "" },
			{ "213141", "1", "" },
			{ "43", "123", "" },
		};
		if (number == 1)
			return { "21", "1", "" };
		if (number == 2)
			return { "", "12", "" };
		if (number <= 6 && number >= 3)
			return four[number - 3];
		if (number <= 38 && number >= 7)
			return dx7[number - 7];
		return { "", "123456", "" };
	}

	static auto algorithm_count(u8 number) -> int
	{
		return number <= 2 ? 2 : number <= 6 ? 4 : 6;
	}

	static auto preset_route(Algorithm const &preset, int source, int dest)
	    -> u8
	{
		auto matches = [source, dest](char const *edge) {
			for (; edge[0] && edge[1]; edge += 2)
				if (edge[0] - '1' == source && edge[1] - '1' == dest)
					return true;
			return false;
		};
		if (matches(preset.feedback))
			return 32;
		return matches(preset.edges) ? 64 : 0;
	}

	static auto preset_carrier(Algorithm const &preset, int op) -> u8
	{
		for (auto const *carrier { preset.carriers }; *carrier; ++carrier)
			if (*carrier - '1' == op)
				return 255;
		return 0;
	}

	static void apply_preset(ParameterStore &p, u8 number)
	{
		if (!number || number > 39)
			return;
		auto const preset { algorithm(number) };
		p.set(0, static_cast<u8>(algorithm_count(number)));
		for (int source { }; source < MatrixFMVoice::operator_count; ++source) {
			p.set(MatrixFMVoice::operator_base
			        + source * MatrixFMVoice::operator_stride + 4,
			    preset_carrier(preset, source));
			for (int dest { }; dest < MatrixFMVoice::operator_count; ++dest)
				p.set(MatrixFMVoice::matrix_base
				        + source * MatrixFMVoice::operator_count + dest,
				    preset_route(preset, source, dest));
		}
	}

	static auto current_preset(InstrumentEditor const &editor, int count) -> u8
	{
		for (u8 number { 1 }; number <= 39; ++number) {
			if (algorithm_count(number) != count)
				continue;
			auto const preset { algorithm(number) };
			bool matches { true };
			for (int source { }; source < count; ++source) {
				matches &= editor.value(MatrixFMVoice::operator_base
				               + source * MatrixFMVoice::operator_stride + 4)
				    == preset_carrier(preset, source);
				for (int dest { }; dest < count; ++dest)
					matches
					    &= editor.value(MatrixFMVoice::matrix_base
					           + source * MatrixFMVoice::operator_count + dest)
					    == preset_route(preset, source, dest);
			}
			if (matches)
				return number;
		}
		return 0;
	}

	static auto compact_preset_name(u8 value) -> CL::String
	{
		if (!value)
			return CL::String("CUS");
		if (value == 1)
			return CL::String("FM2");
		if (value == 2)
			return CL::String("AD2");
		if (value <= 6)
			return CL::format("M{}", value - 2);
		if (value <= 38)
			return CL::format("D{}", value - 6);
		return CL::String("PAR");
	}

	static void edit(InstrumentEditor &editor)
	{
		auto const dx { editor.value(MatrixFMVoice::dx_mode_index) != 0 };
		int const count { CL::Math::clamp<int>(editor.value(0), 1, 6) };
		editor.tracker_parameter_automation();
		editor.tracker_fixed_grid();
		auto label = [&](int row, int column, CL::StringView text) {
			editor.tracker_label(row, column * 8, text);
		};
		auto field = [&](int row, int column, int character, int parameter,
		                 ParameterFormatter formatter = nullptr,
		                 EditorCellStyle style = EditorCellStyle::Normal) {
			editor.tracker_parameter(
			    row, column, character * 8, parameter, formatter, style);
		};
		constexpr char const *operators[] { "A", "B", "C", "D", "E", "F" };

		if (editor.tracker_page() == 0) {
			label(0, 0, "OPS");
			field(0, 0, 4, 0);
			label(0, 8, "ALG");
			editor.tracker_choice(0, 1, 12 * 8, current_preset(editor, count),
			    39, compact_preset_name, apply_preset);
			label(0, 17, "DX");
			field(0, 2, 20, MatrixFMVoice::dx_mode_index, on_off);
			label(0, 24, "HQ");
			field(0, 3, 27, MatrixFMVoice::quality_index, on_off);
			constexpr char const *labels[] { "WAVE", "MODE", "COARS", "FINE",
				"LEVEL", "OUT", "PHASE", "PULSE", "RESET" };
			constexpr int offsets[] { 0, 7, 1, 2, 3, 4, 5, 6, 0 };
			for (int op { }; op < 6; ++op) {
				int const x { 7 + op * 6 };
				label(1, x, operators[op]);
				for (int row { }; row < 9; ++row) {
					if (!op)
						label(row + 2, 0, labels[row]);
					int parameter { MatrixFMVoice::operator_base
						+ op * MatrixFMVoice::operator_stride + offsets[row] };
					if (dx && (row == 2 || row == 3))
						parameter = MatrixFMVoice::dx_frequency_base + op * 3
						    + row - 2;
					if (row == 8)
						parameter = MatrixFMVoice::reset_base + op;
					ParameterFormatter format { nullptr };
					if (row == 0)
						format = waveform;
					else if (row == 1)
						format = frequency_mode;
					else if (row == 8)
						format = on_off;
					field(row + 2, op, x, parameter, format);
				}
				if (dx)
					field(11, op, x,
					    MatrixFMVoice::dx_frequency_base + op * 3 + 2);
			}
			if (dx)
				label(11, 0, "DETUN");
			label(12, 0, "VOL");
			field(12, 0, 4, 1);
			label(12, 9, "PAN");
			field(12, 1, 13, 2);
			label(12, 18, "FLT");
			field(12, 2, 22, 3, filter_name);
			label(12, 28, "CUT");
			field(12, 3, 32, 4);
			label(12, 36, "RES");
			field(12, 4, 40, 5);
			label(13, 0, "DRY");
			field(13, 0, 4, 6);
			label(13, 9, "CHO");
			field(13, 1, 13, 7);
			label(13, 18, "DEL");
			field(13, 2, 22, 8);
			label(13, 28, "REV");
			field(13, 3, 32, 9);
			return;
		}

		label(0, 0, "ROUTING");
		label(0, 21, dx ? "DX ENVELOPES" : "ADSR ENVELOPES");
		label(1, 0, "S>D");
		for (int op { }; op < 6; ++op) {
			label(1, 3 + op * 3, operators[op]);
			label(1, 25 + op * 3, operators[op]);
			label(2 + op, 0, operators[op]);
			for (int dest { }; dest < 6; ++dest)
				field(2 + op, dest, 3 + dest * 3,
				    MatrixFMVoice::matrix_base + op * 6 + dest, nullptr,
				    op == dest ? EditorCellStyle::Feedback
				               : EditorCellStyle::Matrix);
		}
		constexpr char const *adsr[] { "ATK", "DEC", "SUS", "REL" };
		constexpr char const *dx_labels[] { "R1", "R2", "R3", "R4", "L1", "L2",
			"L3", "L4" };
		int const rows { dx ? 8 : 4 };
		for (int row { }; row < rows; ++row) {
			label(2 + row, 21, dx ? dx_labels[row] : adsr[row]);
			for (int op { }; op < 6; ++op) {
				int const parameter { dx
					    ? MatrixFMVoice::dx_envelope_base + op * 8 + row
					    : MatrixFMVoice::envelope_base + op * 4 + row };
				field(2 + row, op + 6, 25 + op * 3, parameter);
			}
		}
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
	registry.register_type<MatrixFM>();
}

} // namespace HexKit

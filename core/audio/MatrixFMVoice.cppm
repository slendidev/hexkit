export module HexKit:MatrixFMVoice;

import CommonLib;
import :Sample;
import :InstrumentTypes;

export namespace HexKit {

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

	void reset() override { *this = MatrixFMVoice { }; }

	auto trigger(ParameterStore const &p, SampleData const &, MidiNote note,
	    u32 rate) -> bool override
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

	void set_note(
	    ParameterStore const &parameters, MidiNote note, u32 rate) override
	{
		m_note = note;
		set_pitch(parameters, note.value(), rate);
	}

	void set_pitch(ParameterStore const &, double pitch, u32 rate) override
	{
		m_pitch = pitch;
		m_rate = rate;
		m_frequency = 440.0 * CL::Math::pow(2.0, (pitch - 69) / 12.0);
		m_dirty = true;
	}

	auto needs_fast_gain(ParameterStore const &parameters) const
	    -> bool override
	{
		return parameters.get(quality_index) != 0
		    && parameters.get(dx_mode_index) == 0;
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
	    ParameterModulations const &modulations) override
	{
		for (usize slot { }; slot < modulations.size(); ++slot) {
			auto const target { modulations[slot].target };
			auto const value { modulations[slot].amount };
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
			set_pitch(p, m_pitch, rate);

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
			filter_mode_from_parameter(static_cast<u8>(parameter(p, 3))),
			static_cast<u8>(parameter(p, 4)), static_cast<u8>(parameter(p, 5)),
			static_cast<u8>(parameter(p, 6)), static_cast<u8>(parameter(p, 7)),
			static_cast<u8>(parameter(p, 8)),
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
	MidiNote m_note { };
	double m_pitch { };
};

}

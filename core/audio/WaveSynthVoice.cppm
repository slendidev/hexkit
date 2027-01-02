export module HexKit:WaveSynthVoice;

import CommonLib;
import :Sample;
import :InstrumentTypes;

export namespace HexKit {

class WaveSynthVoice final : public InstrumentVoice {
public:
	void reset() override { *this = WaveSynthVoice { }; }

	auto trigger(ParameterStore const &p, SampleData const &, MidiNote note,
	    u32 rate) -> bool override
	{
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
		m_step = 440.0 * CL::Math::pow(2.0, (pitch - 69) / 12.0) / rate;
	}

	auto render(ParameterStore const &p, u32 rate, InstrumentFrame &out)
	    -> bool override
	{
		if (rate != m_rate)
			set_pitch(p, m_pitch, rate);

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
			value * CL::Math::min(1.f, 2.f * pan),
			filter_mode_from_parameter(p.get(2)), p.get(3), p.get(4), p.get(5),
			p.get(6), p.get(7), p.get(8) };
		return true;
	}

private:
	MidiNote m_note { };
	double m_pitch { };
	u32 m_rate { }, m_noise { 0xace1u };
	double m_phase { }, m_step { };
	int m_size { }, m_shape { -1 }, m_mult { }, m_warp { }, m_scan { },
	    m_mirror { };
	i8 m_wave[1024] { };
};

}

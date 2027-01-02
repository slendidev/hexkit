export module HexKit:SamplerVoice;

import CommonLib;
import :Sample;
import :InstrumentTypes;

export namespace HexKit {

class SamplerVoice final : public InstrumentVoice {
public:
	void reset() override { *this = SamplerVoice { }; }

	auto trigger(ParameterStore const &p, SampleData const &sample,
	    MidiNote note, u32 rate) -> bool override
	{
		m_sample = &sample;
		if (!m_sample->size())
			return false;

		unsigned const slices { p.get(0) };
		usize const total { m_sample->size() };
		usize const slice {
			static_cast<usize>(slices ? unsigned(note.value()) % slices : 0),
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

	void set_note(ParameterStore const &p, MidiNote note, u32 rate) override
	{
		set_pitch(p, note.value(), rate);
	}

	void set_pitch(ParameterStore const &p, double pitch, u32 rate) override
	{
		int const detune { p.get(2) };
		double const semitones {
			(p.get(0) ? pitch - int(m_trigger_note.value()) : pitch - 60)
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
		out = { m_held[0], m_held[1], filter_mode_from_parameter(p.get(4)),
			p.get(5), p.get(6), p.get(7), p.get(8), p.get(9), p.get(10) };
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
	MidiNote m_trigger_note { };
	bool m_reverse { };
	unsigned m_degrade_counter { };
	float m_held[2] { };
};

}

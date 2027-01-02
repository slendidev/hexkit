module;
#include "prism/PrismSynthDSP.h"

export module HexKit:PrismSynthVoice;

import CommonLib;
import :Sample;
import :InstrumentTypes;

export namespace HexKit {

struct PrismSynthVoice final : InstrumentVoice {
	enum Parameter : u8 {
		Engine,
		Harmonics,
		Timbre,
		Morph,
		Decay,
		Colour,
		Aux,
		Level,
		Pan,
		Release,
		Filter,
		Cutoff,
		Resonance,
		Dry,
		Chorus,
		Delay,
		Reverb,
		Count
	};

	void reset() override
	{
		m_dsp.reset();
		clear_controls();
		m_released = false;
		m_gain = 1.f;
	}

	auto trigger(ParameterStore const &, SampleData const &, MidiNote note,
	    u32 rate) -> bool override
	{
		if (!rate)
			return false;
		clear_controls();
		m_note = note;
		m_pitch = note.value();
		m_released = false;
		m_gain = 1.f;
		m_dsp.trigger();
		return true;
	}

	void set_note(
	    ParameterStore const &parameters, MidiNote note, u32 rate) override
	{
		m_note = note;
		set_pitch(parameters, note.value(), rate);
	}

	void set_pitch(ParameterStore const &, double pitch, u32) override
	{
		m_pitch = pitch;
	}

	auto release() -> bool override
	{
		m_dsp.release();
		m_released = true;
		return true;
	}

	auto needs_fast_gain(ParameterStore const &) const -> bool override
	{
		return true;
	}

	void set_parameter_automation(u8 index, u8 value) override
	{
		if (index < Count) {
			m_automation[index] = value;
			m_automation_set[index] = true;
		}
	}

	void set_parameter_modulation(ParameterModulations const &mods) override
	{
		m_mods = mods;
	}

	auto render(ParameterStore const &p, u32 rate, InstrumentFrame &out)
	    -> bool override
	{
		if (!rate || p.size() < Count)
			return false;
		auto const smoothing { CL::Math::min(1.f, 500.f / rate) };
		for (usize i { }; i < m_mods.size(); ++i) {
			if (m_targets[i] != m_mods[i].target) {
				m_targets[i] = m_mods[i].target;
				m_smoothed[i] = 0.f;
			}
			m_smoothed[i] += (m_mods[i].amount - m_smoothed[i]) * smoothing;
		}

		auto value = [&](Parameter index) {
			float v { float(
				m_automation_set[index] ? m_automation[index] : p.get(index)) };
			for (usize i { }; i < m_mods.size(); ++i)
				if (m_targets[i] == index)
					v += 255.f * m_smoothed[i];
			auto const &d { p.definition(index) };
			return CL::Math::clamp(v, float(d.min), float(d.max));
		};

		auto unit = [&](Parameter index) { return value(index) / 255.f; };

		PrismSynthDSP::Controls c;
		c.engine = int(value(Engine) + .5f);
		c.note = float(m_pitch);
		c.harmonics = unit(Harmonics);
		c.timbre = unit(Timbre);
		c.morph = unit(Morph);
		c.decay = unit(Decay);
		c.colour = unit(Colour);
		if (m_released) {
			float const t { unit(Release) };
			float const seconds { .01f + 8.f * t * t };
			m_gain = CL::Math::max(0.f, m_gain - 1.f / (seconds * rate));
			if (m_gain <= 0.f)
				return false;
		}

		auto const frame { m_dsp.render(c, rate) };
		float const aux { unit(Aux) };
		float const sample { (frame.main * (1.f - aux) + frame.aux * aux)
			* unit(Level) * m_gain };
		float const pan { unit(Pan) };

		out = {
			sample * CL::Math::min(1.f, 2.f * (1.f - pan)),
			sample * CL::Math::min(1.f, 2.f * pan),
			filter_mode_from_parameter(u8(value(Filter))),
			u8(value(Cutoff)),
			u8(value(Resonance)),
			u8(value(Dry)),
			u8(value(Chorus)),
			u8(value(Delay)),
			u8(value(Reverb)),
		};
		return true;
	}

private:
	void clear_controls()
	{
		m_mods = { };
		for (auto &set : m_automation_set)
			set = false;
		for (usize i { }; i < m_mods.size(); ++i) {
			m_targets[i] = 255;
			m_smoothed[i] = 0.f;
		}
	}

	PrismSynthDSP m_dsp;
	MidiNote m_note { };
	double m_pitch { };
	ParameterModulations m_mods { };
	u8 m_automation[Count] { };
	bool m_automation_set[Count] { };
	u8 m_targets[instrument_modulation_slots] { };
	float m_smoothed[instrument_modulation_slots] { };
	float m_gain { 1.f };
	bool m_released { };
};

} // namespace HexKit

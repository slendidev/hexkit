export module HexKit:AudioProcessing;

import CommonLib;
import :AppData;
import :InstrumentTypes;

export namespace HexKit::AudioProcessing {

enum class AudioChannel : usize { Left, Right };

struct StereoSamples {
	auto operator[](AudioChannel channel) -> float &
	{
		return m_values[static_cast<usize>(channel)];
	}

	auto operator[](AudioChannel channel) const -> float const &
	{
		return m_values[static_cast<usize>(channel)];
	}

private:
	CL::Array<float, 2> m_values { };
};

struct MixBus {
	StereoSamples dry { }, chorus { }, delay { }, reverb { };
};

struct DJFilter {
	float low[4][2] { }, high[4][2] { };
	float lp { 1.f }, hp { }, lp_mix { }, hp_mix { };
	float target_lp { 1.f }, target_hp { }, target_lm { }, target_hm { };
	float smoothing { };
	u8 last_value { 128 };
	u32 last_rate { };

	void configure(u8 value, u32 rate)
	{
		if (value == last_value && rate == last_rate)
			return;

		last_value = value;
		last_rate = rate;
		smoothing = 1.f - CL::Math::exp(-1.f / (.01f * rate));
		double const cutoff {
			CL::Math::min<double>(rate * .45, ProjectData::dj_cutoff(value)),
		};
		float const coefficient {
			float(1.0 - CL::Math::exp(-6.283185307179586 * cutoff / rate)),
		};
		target_lm = value < 128 ? CL::Math::min(1.f, (128 - value) / 8.f) : 0.f;
		target_hm = value > 128 ? CL::Math::min(1.f, (value - 128) / 8.f) : 0.f;
		target_lp = value < 128 ? coefficient : 1.f;
		target_hp = value > 128 ? coefficient : 0.f;
	}

	void process(MixBus &bus)
	{
		lp += (target_lp - lp) * smoothing;
		hp += (target_hp - hp) * smoothing;
		lp_mix += (target_lm - lp_mix) * smoothing;
		hp_mix += (target_hm - hp_mix) * smoothing;
		CL::Array<StereoSamples *, 4> signals {
			&bus.dry,
			&bus.chorus,
			&bus.delay,
			&bus.reverb,
		};

		for (usize b { }; b < signals.size(); ++b)
			for (usize ch { }; ch < 2; ++ch) {
				float &x { (*signals[b])[static_cast<AudioChannel>(ch)] };
				low[b][ch] += lp * (x - low[b][ch]);
				high[b][ch] += hp * (x - high[b][ch]);
				x += lp_mix * (low[b][ch] - x) - hp_mix * high[b][ch];
			}
	}
};

struct Filter {
	double z1[2] { }, z2[2] { };
	double b0 { }, b1 { }, b2 { }, a1 { }, a2 { };
	CL::Option<FilterMode> last_mode;
	float last_cutoff { }, last_resonance { }, last_rate { };
	auto process(float input, AudioChannel channel, FilterMode mode,
	    float cutoff, float resonance, float rate) -> float
	{
		if (mode == FilterMode::Bypass) {
			last_mode = { };
			z1[0] = z1[1] = z2[0] = z2[1] = 0;
			return input;
		}

		if (!last_mode || mode != *last_mode || cutoff != last_cutoff
		    || resonance != last_resonance || rate != last_rate) {
			last_mode = CL::Option<FilterMode> { mode };
			last_cutoff = cutoff;
			last_resonance = resonance;
			last_rate = rate;
			// RBJ biquad coefficients; clamp the top end below Nyquist.
			double const f {
				CL::Math::min<double>(
				    rate * .45, 20.0 * CL::Math::pow(1000.0, cutoff / 255.0)),
			};
			double const w { 6.283185307179586 * f / rate };
			double const cs { CL::Math::cos(w) };
			double const sn { CL::Math::sin(w) };
			double const q { .707 + resonance / 255.0 * 8.0 };
			double const alpha { sn / (2 * q) };
			double const a0 { 1 + alpha };

			switch (mode) {
			case FilterMode::Highpass:
				b0 = (1 + cs) / 2;
				b1 = -(1 + cs);
				b2 = b0;
				break;
			case FilterMode::Bandpass:
				b0 = alpha;
				b1 = 0;
				b2 = -alpha;
				break;
			case FilterMode::Bandstop:
				b0 = 1;
				b1 = -2 * cs;
				b2 = 1;
				break;
			default:
				b0 = (1 - cs) / 2;
				b1 = 1 - cs;
				b2 = b0;
				break;
			}

			a1 = -2 * cs / a0;
			a2 = (1 - alpha) / a0;
			b0 /= a0;
			b1 /= a0;
			b2 /= a0;
		}

		auto const index { static_cast<usize>(channel) };
		double const out { b0 * input + z1[index] };
		z1[index] = b1 * input - a1 * out + z2[index];
		z2[index] = b2 * input - a2 * out;

		return static_cast<float>(out);
	}
};

inline constexpr unsigned effect_capacity { 65536 };
inline constexpr unsigned reverb_capacity { 8192 };

struct EffectState {
	using EffectLine = CL::Array<CL::Array<float, 2>, effect_capacity>;
	EffectLine m_delay { }, m_chorus { };
	float m_comb[4][reverb_capacity][2] { };
	float m_allpass[2][reverb_capacity][2] { };
	float m_damping[4][2] { };
	unsigned m_effect_position { }, m_reverb_position { };
	double m_chorus_phase { };
};

inline void process_effects(EffectState &state, MixBus const &buses, u32 rate,
    double tempo, float &left, float &right)
{
	unsigned echo {
		CL::Math::clamp<unsigned>(
		    unsigned(rate * 30.0 / tempo), 1, effect_capacity - 1),
	};
	unsigned echo_at {
		(state.m_effect_position + effect_capacity - echo) % effect_capacity,
	};
	float echoes[2] { state.m_delay[echo_at][0], state.m_delay[echo_at][1] };
	float returns[2] { };
	constexpr double comb_times[] { .0297, .0371, .0411, .0437 };
	constexpr double allpass_times[] { .005, .0017 };

	for (int ch { 0 }; ch < 2; ++ch) {
		auto const side { static_cast<AudioChannel>(ch) };
		state.m_delay[state.m_effect_position][ch]
		    = buses.delay[side] + echoes[1 - ch] * .35f;
		double const delay {
			rate
			    * (.013
			        + .003
			            * CL::Math::sin(
			                state.m_chorus_phase + ch * 3.141592653589793)),
		};
		unsigned whole {
			CL::Math::clamp<unsigned>(unsigned(delay), 1, effect_capacity - 2),
		};
		float const fraction { float(delay - unsigned(delay)) };
		unsigned const at {
			(state.m_effect_position + effect_capacity - whole)
			    % effect_capacity,
		};
		unsigned previous { (at + effect_capacity - 1) % effect_capacity };
		float const chorus {
			state.m_chorus[at][ch] * (1.f - fraction)
			    + state.m_chorus[previous][ch] * fraction,
		};
		state.m_chorus[state.m_effect_position][ch] = buses.chorus[side];
		float reverb { };

		for (int i { 0 }; i < 4; ++i) {
			unsigned length {
				CL::Math::clamp<unsigned>(
				    unsigned(rate * (comb_times[i] + ch * .0005)), 1,
				    reverb_capacity - 1),
			};
			unsigned read {
				(state.m_reverb_position + reverb_capacity - length)
				    % reverb_capacity,
			};
			float const delayed { state.m_comb[i][read][ch] };
			state.m_damping[i][ch] += .25f * (delayed - state.m_damping[i][ch]);
			state.m_comb[i][state.m_reverb_position][ch]
			    = buses.reverb[side] + .75f * state.m_damping[i][ch];
			reverb += delayed * .25f;
		}

		for (int i { 0 }; i < 2; ++i) {
			unsigned length {
				CL::Math::clamp<unsigned>(
				    unsigned(rate * allpass_times[i]), 1, reverb_capacity - 1),
			};
			unsigned read {
				(state.m_reverb_position + reverb_capacity - length)
				    % reverb_capacity,
			};
			float const delayed { state.m_allpass[i][read][ch] };
			float const output { delayed - .5f * reverb };
			state.m_allpass[i][state.m_reverb_position][ch]
			    = reverb + .5f * output;
			reverb = output;
		}

		returns[ch] = echoes[ch] * .6f + reverb * .4f + chorus * .6f;
	}

	left += returns[0];
	right += returns[1];
	state.m_chorus_phase += 6.283185307179586 * .3 / rate;
	if (state.m_chorus_phase >= 6.283185307179586)
		state.m_chorus_phase -= 6.283185307179586;
	state.m_effect_position = (state.m_effect_position + 1) % effect_capacity;
	state.m_reverb_position = (state.m_reverb_position + 1) % reverb_capacity;
}

}

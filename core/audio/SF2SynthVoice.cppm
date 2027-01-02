module;

#include <hexkit_tsf.h>
#include <limits.h>

export module HexKit:SF2SynthVoice;

import CommonLib;
import :Sample;
import :InstrumentTypes;

export namespace HexKit {

struct SF2SynthVoice final : InstrumentVoice {
	struct PreparedFont {
		explicit PreparedFont(SampleData const &sample)
		    : owner { sample.soundfont }
		    , sample { &sample }
		    , generation { sample.generation }
		    , font { copy_soundfont(owner->font) }
		{
		}

		~PreparedFont()
		{
			if (font)
				close_soundfont(font);
		}

		PreparedFont(PreparedFont const &) = delete;
		PreparedFont(PreparedFont &&) = delete;
		auto operator=(PreparedFont const &) -> PreparedFont & = delete;
		auto operator=(PreparedFont &&) -> PreparedFont & = delete;

		CL::Arc<Soundfont> owner;
		SampleData const *sample;
		u64 generation;
		tsf *font;
		int max_layers { };
		bool seen { };
	};

	SF2SynthVoice() = default;
	~SF2SynthVoice() override = default;
	SF2SynthVoice(SF2SynthVoice const &) = delete;
	SF2SynthVoice(SF2SynthVoice &&) = delete;
	auto operator=(SF2SynthVoice const &) -> SF2SynthVoice & = delete;
	auto operator=(SF2SynthVoice &&) -> SF2SynthVoice & = delete;

	void reset() override
	{
		m_current = nullptr;
		m_sample = nullptr;
		m_generation = 0;
		m_rate = 0;
		m_note = { };
	}

	void begin_sample_preparation() override
	{
		for (auto &context : m_fonts.iter())
			context->seen = false;
	}

	auto prepare_sample(SampleData const &sample, usize max_notes)
	    -> bool override
	{
		if (!sample.soundfont.get() || !sample.soundfont->font)
			return true;

		PreparedFont *context { };
		for (auto &candidate : m_fonts.iter()) {
			if (candidate->sample == &sample
			    && candidate->generation == sample.generation
			    && candidate->owner.get() == sample.soundfont.get()) {
				context = candidate.get();
				break;
			}
		}

		if (!context) {
			if (m_fonts.reserve(m_fonts.size() + 1).is_err())
				return false;

			auto created { CL::Box<PreparedFont>::make(sample) };
			if (created.is_err() || !(*created)->font)
				return false;

			context = (*created).get();
			context->max_layers = context->owner->max_note_layers;
			if (!tsf_channel_set_presetindex(context->font, 0, 0))
				return false;
			m_fonts.push(CL::move(*created));
		}

		context->seen = true;
		auto const active { tsf_active_voice_count(context->font) };
		auto const layers { static_cast<usize>(context->max_layers) };
		if (layers
		    && max_notes > (static_cast<usize>(INT_MAX) - active) / layers)
			return false;

		auto const required { static_cast<int>(active + max_notes * layers) };
		return hexkit_tsf_reserve_voices(context->font, required) != 0;
	}

	void end_sample_preparation() override
	{
		for (usize i { }; i < m_fonts.size();) {
			if (m_fonts[i]->seen) {
				++i;
				continue;
			}

			if (m_fonts[i].get() == m_current) {
				m_current = nullptr;
				m_sample = nullptr;
			}
			m_fonts.remove_at(i);
		}
	}

	auto trigger(ParameterStore const &p, SampleData const &sample,
	    MidiNote note, u32 rate) -> bool override
	{
		if (!sample.soundfont.get())
			return false;

		PreparedFont *prepared { };
		for (auto &candidate : m_fonts.iter()) {
			if (candidate->sample == &sample
			    && candidate->generation == sample.generation
			    && candidate->owner.get() == sample.soundfont.get()) {
				prepared = candidate.get();
				break;
			}
		}
		if (!prepared)
			return false;

		auto *font { prepared->font };
		if (prepared != m_current || m_sample != &sample
		    || m_generation != sample.generation)
			hexkit_tsf_kill_voices(font);
		else
			tsf_channel_sounds_off_all(font, 0);
		hexkit_tsf_reset_tuning(font);
		tsf_set_output(font, TSF_STEREO_INTERLEAVED, rate, 0.f);

		if (p.get(0) >= tsf_get_presetcount(font)
		    || !tsf_channel_set_presetindex(font, 0, p.get(0)))
			return false;

		m_current = prepared;
		m_sample = &sample;
		m_generation = sample.generation;
		m_note = note;
		m_rate = rate;
		return tsf_channel_note_on(font, 0, note.value(), 1.f) != 0;
	}

	void set_note(
	    ParameterStore const &parameters, MidiNote note, u32 rate) override
	{
		set_pitch(parameters, note.value(), rate);
	}

	void set_pitch(ParameterStore const &, double pitch, u32 rate) override
	{
		if (m_current) {
			auto *font { m_current->font };
			if (rate != m_rate) {
				tsf_set_output(font, TSF_STEREO_INTERLEAVED, rate, 0.f);
				m_rate = rate;
			}

			tsf_channel_set_tuning(font, 0, pitch - int(m_note.value()));
		}
	}

	auto render(ParameterStore const &p, u32 rate, InstrumentFrame &out)
	    -> bool override
	{
		if (!m_current || !m_sample || m_sample->generation != m_generation)
			return false;

		auto *font { m_current->font };
		if (rate != m_rate) {
			tsf_set_output(font, TSF_STEREO_INTERLEAVED, rate, 0.f);
			m_rate = rate;
		}

		float samples[2] { };
		tsf_render_float(font, samples, 1, 0);
		out = { samples[0], samples[1], filter_mode_from_parameter(p.get(1)),
			p.get(2), p.get(3), p.get(4), p.get(5), p.get(6), p.get(7) };
		return tsf_active_voice_count(font) != 0;
	}

private:
	CL::ArrayList<CL::Box<PreparedFont>> m_fonts;
	PreparedFont *m_current { };
	SampleData const *m_sample { };
	u64 m_generation { };
	u32 m_rate { };
	MidiNote m_note { };
};

}

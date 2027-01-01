module;

export module HexKit:AudioEngine;

import CommonLib;
import :AppData;
import :Backend;
import :Instruments;
import :Sample;

export namespace HexKit {

class AudioEngine {
	struct MixBus {
		float dry[2] { }, chorus[2] { }, delay[2] { }, reverb[2] { };
	};

	// Independent filter histories for dry and each effect send.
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
				CL::Math::min<double>(
				    rate * .45, ProjectData::dj_cutoff(value)),
			};
			float const coefficient {
				float(1.0 - CL::Math::exp(-6.283185307179586 * cutoff / rate)),
			};
			target_lm
			    = value < 128 ? CL::Math::min(1.f, (128 - value) / 8.f) : 0.f;
			target_hm
			    = value > 128 ? CL::Math::min(1.f, (value - 128) / 8.f) : 0.f;
			target_lp = value < 128 ? coefficient : 1.f;
			target_hp = value > 128 ? coefficient : 0.f;
		}

		void process(MixBus &bus)
		{
			lp += (target_lp - lp) * smoothing;
			hp += (target_hp - hp) * smoothing;
			lp_mix += (target_lm - lp_mix) * smoothing;
			hp_mix += (target_hm - hp_mix) * smoothing;
			float *signals[] { bus.dry, bus.chorus, bus.delay, bus.reverb };

			for (int b { }; b < 4; ++b)
				for (int ch { }; ch < 2; ++ch) {
					float &x { signals[b][ch] };
					low[b][ch] += lp * (x - low[b][ch]);
					high[b][ch] += hp * (x - high[b][ch]);
					x += lp_mix * (low[b][ch] - x) - hp_mix * high[b][ch];
				}
		}
	};

	struct Filter {
		double z1[2] { }, z2[2] { };
		double b0 { }, b1 { }, b2 { }, a1 { }, a2 { };
		int last_mode { -1 };
		float last_cutoff { }, last_resonance { }, last_rate { };
		auto process(float input, int channel, int mode, float cutoff,
		    float resonance, float rate) -> float
		{
			if (mode == 5) {
				last_mode = -1;
				z1[0] = z1[1] = z2[0] = z2[1] = 0;
				return input;
			}

			if (mode != last_mode || cutoff != last_cutoff
			    || resonance != last_resonance || rate != last_rate) {
				last_mode = mode;
				last_cutoff = cutoff;
				last_resonance = resonance;
				last_rate = rate;
				// RBJ biquad coefficients; clamp the top end below Nyquist.
				double const f {
					CL::Math::min<double>(rate * .45,
					    20.0 * CL::Math::pow(1000.0, cutoff / 255.0)),
				};
				double const w { 6.283185307179586 * f / rate };
				double const cs { CL::Math::cos(w) };
				double const sn { CL::Math::sin(w) };
				double const q { .707 + resonance / 255.0 * 8.0 };
				double const alpha { sn / (2 * q) };
				double const a0 { 1 + alpha };

				switch (mode) {
				case 1:
					b0 = (1 + cs) / 2;
					b1 = -(1 + cs);
					b2 = b0;
					break;
				case 2:
					b0 = alpha;
					b1 = 0;
					b2 = -alpha;
					break;
				case 3:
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

			double const out { b0 * input + z1[channel] };
			z1[channel] = b1 * input - a1 * out + z2[channel];
			z2[channel] = b2 * input - a2 * out;

			return static_cast<float>(out);
		}
	};

	struct Voice {
		bool active { };
		u8 instrument { empty_value }, velocity { 127 }, note { empty_value };
		usize type { };
		MatrixFMVoice matrix_fm;
		CL::Option<CL::Box<InstrumentVoice>> owned_processor;
		InstrumentVoice *processor { };
		Filter filter, highpass;
		float gain { };
		double mod_age { }, release_age { };
		bool released { }, processor_releasing { }, velocity_takeover { };
		CL::Array<double, 4> phase { }, age { }, release_level { },
		    previous { }, random_value { };
		CL::Array<u64, 4> cycle { }, source_event { };
		u64 mod_seed { };
		unsigned mod_countdown { };
		CL::Array<float, static_cast<usize>(ModTarget::Count)> mod_values { };
		float tail[2] { };
	};

	struct TrackState {
		bool active { }, stopped { };
		int song_row { }, section_start { }, chain_row { }, phrase_row { };
		ChainId chain;
		PhraseId phrase;
	};

	struct TableState {
		u8 instrument { empty_value };
		int row { }, elapsed { }, base_note { };
		u8 base_velocity { 127 };
		CL::Array<u8, 3> fx_row { };
		CL::Array<unsigned, 3> fx_elapsed { };
		u32 fast_phase { };
	};

public:
	void toggle(AppData &data, PlaybackRequest request)
	{
		m_playing = !m_playing;
		data.playing = m_playing;

		for (int i { 0 }; i < ProjectData::tracks; ++i) {
			m_voices[i].active = false;
			m_tables[i] = { };
			m_instruments[i] = empty_value;
			data.playheads[i] = { };
		}

		if (m_playing) {
			m_mode = request.mode;
			m_tick = 0;
			m_frames_to_tick = 0;
			initialize_tracks(data, request);
			m_playing = false;

			for (auto const &track : m_tracks.iter())
				m_playing |= track.active;
			data.playing = m_playing;
		}
	}

	auto playing() const -> bool { return m_playing; }

	void preview_note(AppData::NotePreview note) { m_note_request = note; }

	void preview_preset(Instrument &&instrument, InstrumentId id)
	{
		stop_preset_preview();
		m_preset_instrument = CL::move(instrument);
		m_preset_id = id.value;
		m_preset_pending = true;
		m_preset_effects
		    = CL::Option<CL::Box<EffectState>>(CL::Box<EffectState>());
	}

	void release_preset_preview()
	{
		m_preset_pending = false;
		if (m_preset_voice.active)
			release_voice(m_preset_instrument, m_preset_voice);
	}

	void stop_preset_preview()
	{
		m_preset_pending = false;
		m_preset_effects = { };
		m_preset_voice.active = false;
		// Force a fresh processor for sample-backed presets, even if the
		// next preset has the same sample generation.
		m_preset_voice.processor = nullptr;
		m_preset_voice.owned_processor = { };
	}

	auto preview(CL::PathView path) -> bool
	{
		SampleData sample;
		if (!load_wav(path, sample)) {
			stop_preview();

			return false;
		}

		m_preview = CL::move(sample);
		m_preview_position = 0;
		m_preview_gain = 1.f;
		m_preview_releasing = false;
		m_preview_active = true;

		return true;
	}

	void stop_preview() { m_preview_active = false; }
	void release_preview() { m_preview_releasing = true; }

	auto render(AppData &data, AudioBufferView buffer, float output_gain = 1.f)
	    -> usize
	{
		data.playing = m_playing;
		if (buffer.channels != 2 || !buffer.sample_rate)
			return 0;

		usize const frames { buffer.samples.size() / 2 };
		double const tempo {
			static_cast<double>(
			    data.project.project_config.get_byte("tempo").unwrap()),
		};

		if (!m_offline && m_note_request) {
			auto const note { *m_note_request };
			m_note_request = { };
			int pitch { note.note };
			if (note.instrument != empty_value
			    && data.project.instruments[note.instrument].transpose)
				pitch += data.project.transpose;
			m_note_voice.active = false;
			trigger(data, m_note_voice, note.instrument,
			    CL::Math::clamp(pitch, 0, 127), note.velocity,
			    buffer.sample_rate, false);
			m_note_frames = buffer.sample_rate / 4;
		}

		if (!m_offline && m_preset_pending) {
			m_preset_pending = false;
			trigger(data, m_preset_voice, m_preset_id, 60, 100,
			    buffer.sample_rate, false, &m_preset_instrument);
		}

		bool solo { false };

		for (int track { }; track < ProjectData::tracks; ++track) {
			auto const &channel { data.project.mixer[track] };
			solo |= channel.solo;
			m_dj_filters[track].configure(
			    channel.dj_filter, buffer.sample_rate);
		}

		for (usize i { 0 }; i < frames; ++i) {
			if (m_playing && m_frames_to_tick <= 0) {
				if (m_offline && m_tick % ticks_per_row == 0) {
					bool active { false };

					for (auto const &track : m_tracks.iter())
						active |= track.active;
					if (!active) {
						m_playing = false;
						data.playing = false;
						return i;
					}
				}

				if (m_playing)
					tick(data, buffer.sample_rate);
				bool active { false }, stopped { false };

				for (auto const &track : m_tracks.iter()) {
					active |= track.active;
					stopped |= track.stopped;
				}

				if (!active && (!m_offline || stopped)) {
					m_playing = false;
					data.playing = false;

					for (auto &head : data.playheads.iter())
						head = { };
					if (m_offline)
						return i;

					for (auto &voice : m_voices.iter())
						release_voice(data, voice);
				}

				m_frames_to_tick
				    += buffer.sample_rate * 60.0 / (tempo * ticks_per_beat);
			}

			if (m_playing)
				m_frames_to_tick -= 1;
			if (m_playing)
				advance_fast_tables(data, buffer.sample_rate);
			MixBus buses;

			for (int track { }; track < ProjectData::tracks; ++track) {
				auto &voice { m_voices[track] };
				auto const &channel { data.project.mixer[track] };
				MixBus local;
				if (voice.active)
					render_voice(data, voice, buffer.sample_rate, tempo, local);
				else
					for (int ch { }; ch < 2; ++ch) {
						voice.tail[ch] *= .99f;
						local.dry[ch] += voice.tail[ch];
					}
				m_dj_filters[track].process(local);
				float const pan {
					(int(channel.pan) - 128)
					    / (channel.pan < 128 ? 128.f : 127.f),
				};
				float const gain {
					channel.mute || (solo && !channel.solo)
					    ? 0.f
					    : channel.volume / 255.f,
				};

				for (int ch { }; ch < 2; ++ch) {
					float const g {
						gain
						    * (ch == 0 ? 1.f - CL::Math::max(0.f, pan)
						               : 1.f + CL::Math::min(0.f, pan)),
					};
					buses.dry[ch] += local.dry[ch] * g;
					buses.chorus[ch]
					    += local.chorus[ch] * g * channel.chorus / 255.f;
					buses.delay[ch]
					    += local.delay[ch] * g * channel.delay / 255.f;
					buses.reverb[ch]
					    += local.reverb[ch] * g * channel.reverb / 255.f;
					if (!m_offline) {
						float const level {
							CL::Math::max(CL::Math::abs(local.dry[ch]),
							    CL::Math::max(CL::Math::abs(local.chorus[ch])
							            * channel.chorus / 255.f,
							        CL::Math::max(CL::Math::abs(local.delay[ch])
							                * channel.delay / 255.f,
							            CL::Math::abs(local.reverb[ch])
							                * channel.reverb / 255.f)))
							    * g,
						};
						auto &peak { data.channel_peaks[track][ch] };
						peak = CL::Math::max(peak, level);
					}
				}
			}

			if (!m_offline && m_note_voice.active) {
				MixBus audition;
				render_voice(
				    data, m_note_voice, buffer.sample_rate, tempo, audition);
				float const fade {
					CL::Math::min(1.f,
					    float(m_note_frames) / (buffer.sample_rate * .01f)),
				};

				for (int ch { }; ch < 2; ++ch)
					buses.dry[ch] += audition.dry[ch] * fade;
				if (m_note_frames && --m_note_frames == 0)
					m_note_voice.active = false;
			}

			float left { buses.dry[0] };
			float right { buses.dry[1] };
			process_effects(
			    m_effects, buses, buffer.sample_rate, tempo, left, right);
			if (!m_offline && m_preset_effects) {
				MixBus audition;
				if (m_preset_voice.active)
					render_voice(data, m_preset_voice, buffer.sample_rate,
					    tempo, audition, &m_preset_instrument);
				left += audition.dry[0];
				right += audition.dry[1];
				process_effects(**m_preset_effects, audition,
				    buffer.sample_rate, tempo, left, right);
			}
			if (m_preview_active) {
				if (m_preview_releasing)
					m_preview_gain = CL::Math::max(0.f,
					    m_preview_gain - 1.f / (buffer.sample_rate * .01f));
				usize const at { static_cast<usize>(m_preview_position) };
				if (at >= m_preview.size() || m_preview_gain <= 0.f)
					m_preview_active = false;
				else {
					usize const next { CL::Math::min(
						at + 1, m_preview.size() - 1) };
					float const fraction { float(m_preview_position - at) };
					left += (m_preview.frames[2 * at] * (1 - fraction)
					            + m_preview.frames[2 * next] * fraction)
					    * .5f * m_preview_gain;
					right += (m_preview.frames[2 * at + 1] * (1 - fraction)
					             + m_preview.frames[2 * next + 1] * fraction)
					    * .5f * m_preview_gain;
					m_preview_position
					    += double(m_preview.sample_rate) / buffer.sample_rate;
				}
			}

			left *= data.project.master_volume / 255.f;
			right *= data.project.master_volume / 255.f;
			float const peak {
				CL::Math::max(CL::Math::abs(left), CL::Math::abs(right)),
			};
			float const target { peak > .95f ? .95f / peak : 1.f };
			m_limiter_gain = CL::Math::min(target,
			    m_limiter_gain
			        + (1.f - m_limiter_gain) * 20.f / buffer.sample_rate);
			buffer.samples[2 * i]
			    = CL::Math::clamp(left * m_limiter_gain, -1.f, 1.f)
			    * output_gain;
			buffer.samples[2 * i + 1]
			    = CL::Math::clamp(right * m_limiter_gain, -1.f, 1.f)
			    * output_gain;
		}

		for (int track { 0 }; track < ProjectData::tracks; ++track) {
			auto const &voice { m_voices[track] };
			data.playheads[track].sounding_note
			    = voice.active ? voice.note : empty_value;
		}

		return frames;
	}

	static auto export_wav(AppData &data, CL::Path const &directory) -> bool
	{
		int last { -1 };

		for (int row { 0 }; row < ProjectData::song_rows; ++row)
			for (auto const &chain : data.project.song[row].iter())
				if (chain.value != empty_value)
					last = row;
		if (last < 0 || !data.project.project_config.get_byte("tempo").unwrap())
			return false;

		auto const name { data.project.name_without_empty_cells() };
		auto const filename { CL::format("{}.wav", name.view()) };
		CL::Path target { directory };
		target.push(CL::PathView(filename.view()));
		auto file {
			CL::fs::OpenOptions { }.write().create_new().open(target.view()),
		};
		if (file.is_err())
			return false;

		constexpr u32 rate { 48000 };
		StereoWavWriter writer { *file, rate };
		bool ok { writer.good() };
		CL::Box<AudioEngine> engine { };
		engine->m_offline = true;
		engine->m_last_song_row = last;
		auto const saved_heads { data.playheads };
		bool const saved_playing { data.playing };
		engine->toggle(data, PlaybackRequest { });
		float samples[2048] { };
		i16 pcm[2048];
		auto write_frames = [&](usize frames) {
			for (usize i { }; i < frames * 2; ++i)
				pcm[i] = static_cast<i16>(
				    CL::Math::clamp(samples[i], -1.f, 1.f) * 32767.f);
			return writer.write(CL::Span<i16 const>(pcm, frames * 2));
		};

		while (ok && engine->playing()) {
			auto const frames {
				engine->render(
				    data, { CL::Span<float>(samples, 2048), rate, 2 }),
			};
			ok = write_frames(frames);
		}

		for (auto &voice : engine->m_voices.iter())
			release_voice(data, voice);
		for (usize remaining { rate * 2 }; ok && remaining;) {
			usize const frames { CL::Math::min<usize>(remaining, 1024) };
			engine->render(
			    data, { CL::Span<float>(samples, frames * 2), rate, 2 });
			ok = write_frames(frames);
			remaining -= frames;
		}

		data.playheads = saved_heads;
		data.playing = saved_playing;
		bool const finished { writer.finish() };
		ok = ok && finished && file->flush().is_ok();
		bool const closed { file->close().is_ok() };
		if (!ok || !closed)
			(void)CL::fs::remove(target.view());
		return ok && closed;
	}

private:
	void process_phrase_note(AppData const &data, TrackState const &state,
	    PhraseStep const &step, int track, u32 rate, bool &triggered)
	{
		if (step.instrument.value != empty_value)
			m_instruments[track] = step.instrument.value;

		if (step.note == note_off) {
			auto &voice { m_voices[track] };
			release_voice(data, voice);
			return;
		}

		if (step.note == empty_value)
			return;

		u8 const id { m_instruments[track] };
		int const trans {
			m_mode != PlaybackMode::Phrase && state.chain.value != empty_value
			        && id != empty_value
			        && data.project.instruments[id].transpose
			    ? static_cast<i8>(
			          data.project.chains[state.chain.value][state.chain_row]
			              .transpose)
			    : 0,
		};
		int note { int(step.note) + trans };
		if (id != empty_value && data.project.instruments[id].transpose)
			note += data.project.transpose;
		note = CL::Math::clamp(note, 0, 127);
		u8 const velocity {
			static_cast<u8>(step.velocity == empty_value ? 127 : step.velocity),
		};
		trigger(data, m_voices[track], id, note, velocity, rate);
		if (id != empty_value && m_voices[track].active) {
			auto &table { m_tables[track] };
			auto const &instrument { data.project.instruments[id] };
			bool const same { table.instrument == id };
			if (!same || instrument.table_tick != 0)
				table.row = 0;
			else
				table.row = (table.row + 1) % ProjectData::pattern_rows;
			table.instrument = id;
			table.elapsed = 0;
			table.fast_phase = 0;
			table.base_note = note;
			table.base_velocity = velocity;
			if (instrument.table_tick >= 0xfc && instrument.table_tick <= 0xfe)
				table.row = select_table_row(instrument, note, velocity);
			for (int column { 0 }; column < 3; ++column) {
				table.fx_row[column] = 0;
				table.fx_elapsed[column] = 0;
			}

			triggered = true;
			apply_table_row(data, track, rate);

			for (int column { 0 }; column < 3; ++column)
				if (apply_table_fx(data, track, column, rate, 0))
					break;
		}
	}

	static void release_voice(AppData const &data, Voice &voice)
	{
		if (voice.active && !voice.released)
			release_voice(data.project.instruments[voice.instrument], voice);
	}

	static void release_voice(Instrument const &instrument, Voice &voice)
	{
		if (!voice.active || voice.released)
			return;

		voice.processor_releasing
		    = voice.processor && voice.processor->release();
		bool adsr { false };
		for (auto const &mod : instrument.mods.iter())
			adsr |= mod.type == static_cast<u8>(ModType::Adsr);

		if (adsr || voice.processor_releasing) {
			voice.released = true;
			voice.release_age = 0;
			voice.mod_countdown = 0;
		} else {
			voice.active = false;
		}
	}

	void trigger(AppData const &data, Voice &voice, u8 id, int note,
	    u8 velocity, u32 rate, bool publish = true,
	    Instrument const *override_instrument = nullptr)
	{
		if (id == empty_value || note < 0 || note > 127)
			return;

		auto const &instrument { override_instrument
			    ? *override_instrument
			    : data.project.instruments[id] };
		if (instrument.type >= data.instrument_types.size()) {
			voice.active = false;
			return;
		}

		if (!voice.processor || voice.type != instrument.type) {
			auto const &type { data.instrument_types[instrument.type] };
			if (type.name.view() == "MatrixFM") {
				voice.processor = &voice.matrix_fm;
			} else {
				voice.owned_processor
				    = CL::Option<CL::Box<InstrumentVoice>>(type.create_voice());
				voice.processor = (*voice.owned_processor).get();
			}
		}

		bool const same_instrument { voice.active && voice.instrument == id };
		voice.instrument = id;
		voice.type = instrument.type;
		voice.velocity = velocity;
		voice.note = static_cast<u8>(note);
		voice.gain = 0.f;
		voice.mod_age = 0;
		voice.released = false;
		voice.processor_releasing = false;
		voice.release_age = 0;
		voice.age = { };
		voice.previous = { };
		voice.release_level = { };

		for (usize i { }; i < 4; ++i) {
			if (!same_instrument || instrument.mods[i].type != 4
			    || instrument.mods[i].trigger != 0) {
				voice.phase[i] = 0;
				voice.cycle[i] = 0;
				voice.random_value[i] = 0;
			}
		}

		if (publish) {
			++m_event;
			if (id < 128)
				m_instrument_events[id] = m_event;
			for (usize i { }; i < m_voices.size(); ++i)
				if (&m_voices[i] == &voice)
					m_track_events[i] = m_event;
		}
		++voice.mod_seed;
		voice.mod_countdown = 0;
		voice.mod_values = { };
		voice.active = voice.processor->trigger(instrument.parameters,
		    &instrument.sample, static_cast<u8>(note), rate);
	}

	void move_song_row(AppData const &data, TrackState &state, int track)
	{
		int next { state.song_row + 1 };
		if (m_offline) {
			state.song_row = next;
			state.chain_row = 0;
			return;
		}

		if (next >= ProjectData::song_rows
		    || data.project.song[next][track].value == empty_value)
			next = state.section_start;
		state.song_row = next;
		state.chain_row = 0;
	}

	auto resolve_song_chain(AppData const &data, TrackState &state, int track)
	    -> bool
	{
		if (m_offline) {
			if (state.song_row > m_last_song_row)
				return false;

			state.chain = data.project.song[state.song_row][track];
			state.chain_row = 0;
			state.phrase = state.chain.value == empty_value
			    ? PhraseId { }
			    : data.project.chains[state.chain.value][0].phrase;
			return true;
		}

		for (int attempts { 0 }; attempts < ProjectData::song_rows;
		    ++attempts) {
			auto const chain { data.project.song[state.song_row][track] };
			if (chain.value == empty_value)
				return false;

			if (data.project.chains[chain.value][0].phrase.value
			    != empty_value) {
				state.chain = chain;
				state.chain_row = 0;
				state.phrase = data.project.chains[chain.value][0].phrase;

				return true;
			}

			move_song_row(data, state, track);
		}

		return false;
	}

	void initialize_tracks(AppData const &data, PlaybackRequest request)
	{
		for (int track { 0 }; track < ProjectData::tracks; ++track) {
			auto &state { m_tracks[track] };
			state = { };
			state.song_row = CL::Math::min<int>(
			    request.song_row, ProjectData::song_rows - 1);
			if (request.mode == PlaybackMode::Song) {
				if (m_offline) {
					state.active = resolve_song_chain(data, state, track);
					continue;
				}

				if (data.project.song[state.song_row][track].value
				    == empty_value)
					continue;

				state.section_start = state.song_row;

				while (state.section_start > 0
				    && data.project.song[state.section_start - 1][track].value
				        != empty_value)
					--state.section_start;
				state.active = resolve_song_chain(data, state, track);
			} else if (track == request.track) {
				state.chain = request.chain;
				state.chain_row = request.mode == PlaybackMode::Phrase
				    ? request.chain_row
				    : 0;
				if (request.mode == PlaybackMode::Phrase) {
					state.phrase = request.phrase;
					state.active = state.phrase.value != empty_value;
				} else if (state.chain.value != empty_value) {
					state.phrase
					    = data.project.chains[state.chain.value][0].phrase;
					state.active = state.phrase.value != empty_value;
				}
			}
		}
	}

	void advance_track(AppData const &data, TrackState &state, int track)
	{
		if (++state.phrase_row < ProjectData::pattern_rows)
			return;

		state.phrase_row = 0;
		if (m_mode == PlaybackMode::Phrase)
			return;
		++state.chain_row;
		if (state.chain_row < ProjectData::pattern_rows
		    && state.chain.value != empty_value
		    && (!m_offline || state.phrase.value != empty_value)) {
			auto next {
				data.project.chains[state.chain.value][state.chain_row].phrase,
			};
			if (next.value != empty_value) {
				state.phrase = next;
				return;
			}
		}

		state.chain_row = 0;
		if (m_mode == PlaybackMode::Song) {
			move_song_row(data, state, track);
			state.active = resolve_song_chain(data, state, track);
		} else if (state.chain.value != empty_value) {
			state.phrase = data.project.chains[state.chain.value][0].phrase;
			state.active = state.phrase.value != empty_value;
		} else
			state.active = false;
	}

	void tick(AppData &data, u32 rate)
	{
		bool triggered[ProjectData::tracks] { };
		if (m_tick % ticks_per_row == 0) {
			for (int track { 0 }; track < ProjectData::tracks; ++track) {
				auto &state { m_tracks[track] };
				auto &head { data.playheads[track] };
				head = { };
				if (!state.active) {
					release_voice(data, m_voices[track]);
					continue;
				}

				if (m_offline && state.phrase.value == empty_value) {
					release_voice(data, m_voices[track]);
					advance_track(data, state, track);
					continue;
				}

				// Respect edits to the current chain without ever crossing a
				// song gap.
				if (!m_offline && m_mode != PlaybackMode::Phrase) {
					if (m_mode == PlaybackMode::Song
					    && data.project.song[state.song_row][track].value
					        != state.chain.value) {
						state.chain_row = 0;
						if (data.project.song[state.song_row][track].value
						    == empty_value)
							state.song_row = state.section_start;
						state.active = resolve_song_chain(data, state, track);
					}

					if (state.active
					    && data.project
					            .chains[state.chain.value][state.chain_row]
					            .phrase.value
					        == empty_value) {
						state.chain_row = 0;
						if (m_mode == PlaybackMode::Song) {
							move_song_row(data, state, track);
							state.active
							    = resolve_song_chain(data, state, track);
						} else {
							state.phrase
							    = data.project.chains[state.chain.value][0]
							          .phrase;
							state.active = state.phrase.value != empty_value;
						}
					} else if (state.active)
						state.phrase
						    = data.project
						          .chains[state.chain.value][state.chain_row]
						          .phrase;
				}

				if (!state.active) {
					m_voices[track].active = false;
					continue;
				}

				head.active = true;
				head.song_row = state.song_row;
				head.chain_row = state.chain_row;
				head.phrase_row = state.phrase_row;
				head.chain = state.chain;
				head.phrase = state.phrase;
				auto const &step {
					data.project.phrases[state.phrase.value][state.phrase_row],
				};
				bool stop { false };

				for (auto const &effect : step.effects.iter())
					stop |= effect.id == effect_hop && effect.parameter == 0xff;
				if (stop) {
					state.active = false;
					state.stopped = true;
					head = { };
					release_voice(data, m_voices[track]);
					continue;
				}

				process_phrase_note(
				    data, state, step, track, rate, triggered[track]);
				for (auto const &effect : step.effects.iter())
					apply_parameter_effect(m_voices[track], effect);

				advance_track(data, state, track);
			}
		}

		for (int track { 0 }; track < ProjectData::tracks; ++track) {
			auto &state { m_tables[track] };
			if (triggered[track] || !m_voices[track].active
			    || state.instrument == empty_value)
				continue;

			auto const &instrument {
				data.project.instruments[state.instrument],
			};
			u8 const speed { instrument.table_tick };
			if (speed >= 1 && speed <= 0xfb && ++state.elapsed >= speed) {
				state.elapsed = 0;
				state.row = (state.row + 1) % ProjectData::pattern_rows;
				apply_table_row(data, track, rate);
			}

			for (int column { 0 }; column < 3; ++column) {
				unsigned fx_rate {
					CL::Math::max<unsigned>(
					    1, instrument.table_fx_rates[column]),
				};
				if (++state.fx_elapsed[column] >= fx_rate) {
					state.fx_elapsed[column] = 0;
					state.fx_row[column] = (state.fx_row[column] + 1)
					    % ProjectData::pattern_rows;
					if (apply_table_fx(data, track, column, rate, 0))
						break;
				}
			}
		}

		refresh_table_playheads(data);
		++m_tick;
	}

	static auto octave_table_row(int note) -> int
	{
		return CL::Math::clamp(note / 12 - 1, 0, 15);
	}

	static auto velocity_table_row(u8 velocity) -> int
	{
		return int(CL::Math::min<unsigned>(velocity, 127) * 16 / 128);
	}

	static auto note_table_row(Instrument const &instrument, int note) -> int
	{
		int row { 0 };

		for (int step { 0 }; step < note; ++step) {
			row = (row + 1) % ProjectData::pattern_rows;
			// Follow the row sequence, so a HOP00 on row C yields a 12-row
			// cycle.
			for (int hops { 0 }; hops < ProjectData::pattern_rows; ++hops) {
				bool jumped { false };

				for (auto const &effect :
				    instrument.table[row].effects.iter()) {
					if (effect.id == effect_hop || effect.id == effect_tho) {
						int target { effect.parameter & 0x0f };
						if (target != row) {
							row = target;
							jumped = true;
						}

						break;
					}
				}

				if (!jumped)
					break;
			}
		}

		return row;
	}

	static auto select_table_row(
	    Instrument const &instrument, int note, u8 velocity) -> int
	{
		switch (instrument.table_tick) {
		case 0xfc:
			return octave_table_row(note);
		case 0xfd:
			return velocity_table_row(velocity);
		case 0xfe:
			return note_table_row(instrument, note);
		default:
			return 0;
		}
	}

	void apply_table_row(AppData const &data, int track, u32 rate)
	{
		auto &state { m_tables[track] };
		if (state.instrument == empty_value)
			return;

		auto const &instrument { data.project.instruments[state.instrument] };
		auto const &step { instrument.table[state.row] };
		auto &voice { m_voices[track] };
		if (step.transpose_set && voice.processor) {
			int const note {
				CL::Math::clamp(
				    state.base_note + int(static_cast<i8>(step.transpose)), 0,
				    127),
			};
			voice.note = static_cast<u8>(note);
			voice.processor->set_note(
			    instrument.parameters, static_cast<u8>(note), rate);
		}

		if (step.volume != empty_value)
			voice.velocity = step.volume;
	}

	// Returns true if THO redirected every column and handled the destination.
	auto apply_table_fx(
	    AppData const &data, int track, int column, u32 rate, int depth) -> bool
	{
		if (depth >= ProjectData::pattern_rows)
			return true;

		auto &state { m_tables[track] };
		auto const &instrument { data.project.instruments[state.instrument] };

		for (int hops { 0 }; hops < ProjectData::pattern_rows; ++hops) {
			auto const effect {
				instrument.table[state.fx_row[column]].effects[column],
			};
			if (effect.id == effect_hop) {
				state.fx_row[column] = effect.parameter & 0x0f;
				continue;
			}

			if (effect.id == effect_tho) {
				u8 const target { static_cast<u8>(effect.parameter & 0x0f) };
				state.row = target;
				state.elapsed = 0;
				state.fast_phase = 0;

				for (int i { 0 }; i < 3; ++i) {
					state.fx_row[i] = target;
					state.fx_elapsed[i] = 0;
				}

				apply_table_row(data, track, rate);

				for (int i { 0 }; i < 3; ++i)
					if (apply_table_fx(data, track, i, rate, depth + 1))
						break;
				return true;
			}

			if (effect.id == effect_volume)
				m_voices[track].velocity = effect.parameter;
			else
				apply_parameter_effect(m_voices[track], effect);
			return false;
		}

		return false;
	}

	static void apply_parameter_effect(Voice &voice, Effect const &effect)
	{
		if (!voice.active || !voice.processor
		    || effect.id < effect_parameter_base
		    || effect.id >= effect_parameter_limit)
			return;
		voice.processor->set_parameter_automation(
		    effect.id - effect_parameter_base, effect.parameter);
	}

	void refresh_table_playheads(AppData &data) const
	{
		for (int track { 0 }; track < ProjectData::tracks; ++track) {
			auto &head { data.playheads[track] };
			auto const &table { m_tables[track] };
			head.table_active
			    = m_voices[track].active && table.instrument != empty_value;
			if (head.table_active) {
				head.table_instrument = InstrumentId { table.instrument };
				head.table_row = static_cast<u8>(table.row);
				head.table_fx_rows = table.fx_row;
			}
		}
	}

	void advance_fast_tables(AppData &data, u32 rate)
	{
		bool updated { false };

		for (int track { 0 }; track < ProjectData::tracks; ++track) {
			auto &state { m_tables[track] };
			if (!m_voices[track].active || state.instrument == empty_value
			    || data.project.instruments[state.instrument].table_tick
			        != 0xff)
				continue;

			state.fast_phase += 200;

			while (state.fast_phase >= rate) {
				state.fast_phase -= rate;
				state.row = (state.row + 1) % ProjectData::pattern_rows;
				apply_table_row(data, track, rate);
				updated = true;
			}
		}

		if (updated)
			refresh_table_playheads(data);
	}

	void update_mods(
	    Voice &voice, Instrument const &instrument, u32 rate, double tempo)
	{
		double const dt { tempo * ticks_per_beat / (60.0 * rate) };
		if (voice.mod_countdown == 0) {
			voice.mod_countdown = 32;
			voice.mod_values = { };
			voice.velocity_takeover = false;
			auto const prior { voice.previous };
			bool release_done { voice.released };

			for (usize i { }; i < 4; ++i) {
				auto const &m { instrument.mods[i] };
				if (!m.type) {
					voice.previous[i] = 0;
					continue;
				}

				auto const &prev { instrument.mods[(i + 3) % 4] };
				double const control {
					CL::Math::clamp(prior[(i + 3) % 4], 0.0, 1.0),
				};
				double scale { 1 }, speed { 1 };
				if (prev.type && (prev.target == 8 || prev.target == 10))
					scale = control;
				if (prev.type && (prev.target == 9 || prev.target == 10))
					speed = CL::Math::max(.01, control * 2);
				double t { voice.age[i] }, v { }, amount { m.depth / 255.0 };
				auto ramp = [](double x, double duration) {
					return duration <= 0
					    ? 1.0
					    : CL::Math::clamp(x / duration, 0.0, 1.0);
				};
				auto ahd = [&](double age, double attack, double hold,
				               double decay) {
					if (age < attack)
						return ramp(age, attack);

					if (age < attack + hold)
						return 1.0;

					return 1.0 - ramp(age - attack - hold, decay);
				};

				switch (static_cast<ModType>(m.type)) {
				case ModType::Ahd:
					v = ahd(t, m.attack, m.hold, m.decay);
					break;
				case ModType::Adsr:
					if (voice.released) {
						v = voice.release_level[i]
						    * (1 - ramp(voice.release_age, m.release));
						release_done &= voice.release_age >= m.release;
					} else {
						v = t < m.attack ? ramp(t, m.attack)
						                 : 1
						        - (1 - m.sustain / 255.0)
						            * ramp(t - m.attack, m.decay);
						voice.release_level[i] = v;
					}

					break;
				case ModType::Drum: {
					auto const peak { double((m.peak & 15) + 1) / 4 };
					auto const duck { (m.peak >> 4) / 15.0 };
					if (t < peak)
						v = 1 - duck * ramp(t, peak);
					else if (t < peak + m.hold)
						v = 1 - duck + duck * ramp(t - peak, m.hold);
					else
						v = 1 - ramp(t - peak - m.hold, m.decay);
					break;
				}
				case ModType::Trig: {
					u64 event {
						m.source < 128 ? m_instrument_events[m.source]
						               : m_track_events[m.source - 128],
					};
					if (event != voice.source_event[i]) {
						voice.source_event[i] = event;
						voice.age[i] = t = 0;
					}

					v = event ? ahd(t, m.attack, m.hold, m.decay) : 0;
					amount = (int(m.depth) - 128) / 128.0;
					break;
				}
				case ModType::Tracking: {
					double const input {
						double(m.source ? voice.velocity : voice.note),
					};
					v = m.low == m.high ? double(input >= m.high)
					                    : CL::Math::clamp((input - m.low)
					                              / (int(m.high) - int(m.low)),
					                          0.0, 1.0);
					amount = 1;
					voice.velocity_takeover |= m.source == 2;
					break;
				}
				case ModType::Lfo: {
					auto const period {
						double(CL::Math::max(1, int(m.frequency)))
						    * (m.oscillator >= 10 ? 1 : ticks_per_row),
					};
					double &cycles { voice.phase[i] };
					cycles += dt * 32 * speed / period;
					double phase { cycles - CL::Math::floor(cycles) };
					if (cycles >= 1 && m.trigger >= 2)
						phase = m.trigger == 2 ? 1 : 0;
					u64 cycle { static_cast<u64>(cycles) };
					if (cycle != voice.cycle[i]) {
						CL::Random rng { voice.mod_seed + cycle * 4 + i };
						double const r { rng.unit() };
						voice.random_value[i] = m.oscillator % 10 == 9
						    ? CL::Math::clamp(
						          voice.random_value[i] + r - .5, 0.0, 1.0)
						    : r;
						voice.cycle[i] = cycle;
					}

					switch (m.oscillator % 10) {
					case 0:
						v = 1 - 2 * CL::Math::abs(phase - .5);
						break;
					case 1:
						v = .5 + .5 * CL::Math::sin(phase * 6.283185307179586);
						break;
					case 2:
						v = 1 - phase;
						break;
					case 3:
						v = phase;
						break;
					case 4:
						v = (1 - phase) * (1 - phase);
						break;
					case 5:
						v = phase * phase;
						break;
					case 6:
						v = phase < .5;
						break;
					case 7:
						v = phase >= .5;
						break;
					default:
						v = voice.random_value[i];
						break;
					}

					amount = (int(m.depth) - 128) / 128.0;
					v = 2 * v - 1;
					break;
				}
				default:
					break;
				}

				voice.age[i] += dt * 32 * speed;
				voice.previous[i] = v * amount * scale;
				if (m.target < 8)
					voice.mod_values[m.target]
					    += static_cast<float>(voice.previous[i]);
			}

			if (voice.processor) {
				u8 targets[4] { 255, 255, 255, 255 };
				float values[4] { };
				for (int slot { }; slot < 4; ++slot) {
					auto const &mod { instrument.mods[slot] };
					if (mod.type
					    && mod.target >= instrument_parameter_modulation_base
					    && usize(mod.target
					           - instrument_parameter_modulation_base)
					        < instrument.parameters.size()) {
						targets[slot]
						    = mod.target - instrument_parameter_modulation_base;
						values[slot] = float(voice.previous[slot]);
					}
				}
				voice.processor->set_parameter_modulation(targets, values);
			}
			if (release_done && !voice.processor_releasing)
				voice.active = false;
		}
		--voice.mod_countdown;
		if (voice.released)
			voice.release_age += dt;
	}

	void render_voice(AppData const &data, Voice &voice, u32 rate, double tempo,
	    MixBus &buses, Instrument const *override_instrument = nullptr)
	{
		auto const &instrument { override_instrument
			    ? *override_instrument
			    : data.project.instruments[voice.instrument] };
		if (voice.type != instrument.type || !voice.processor) {
			voice.active = false;
			return;
		}

		update_mods(voice, instrument, rate, tempo);
		InstrumentFrame frame;
		voice.active = voice.active
		    && voice.processor->render(instrument.parameters, rate, frame);
		auto mod {
			[&](ModTarget target) {
			    return voice.mod_values[static_cast<usize>(target)];
			},
		};
		auto adjust {
			[&](u8 base, ModTarget target) -> u8 {
			    return static_cast<u8>(CL::Math::clamp(
			        float(base) + 255.f * mod(target), 0.f, 255.f));
			},
		};
		frame.cutoff = adjust(frame.cutoff, ModTarget::Cutoff);
		frame.resonance = adjust(frame.resonance, ModTarget::Resonance);
		frame.dry = adjust(frame.dry, ModTarget::Dry);
		frame.chorus = adjust(frame.chorus, ModTarget::Chorus);
		frame.delay = adjust(frame.delay, ModTarget::Delay);
		frame.reverb = adjust(frame.reverb, ModTarget::Reverb);
		float const pan { CL::Math::clamp(mod(ModTarget::Pan), -1.f, 1.f) };
		float samples[2] {
			frame.left * (1.f - CL::Math::max(0.f, pan)),
			frame.right * (1.f + CL::Math::min(0.f, pan)),
		};
		bool const hq_fm { voice.processor == &voice.matrix_fm
			&& instrument.parameters.get(MatrixFMVoice::quality_index) != 0
			&& instrument.parameters.get(MatrixFMVoice::dx_mode_index) == 0 };
		float target {
			(voice.velocity_takeover
			        ? 1.f
			        : CL::Math::min<unsigned>(voice.velocity, 127) / 127.f)
			    * (hq_fm ? .8f : .5f),
		};
		bool volume_envelope { false };

		for (auto const &m : instrument.mods.iter())
			volume_envelope |= m.target == 0 && m.type >= 1 && m.type <= 3;
		target *= CL::Math::clamp(
		    (volume_envelope ? 0.f : 1.f) + mod(ModTarget::Volume), 0.f, 2.f);
		// Native FM already has per-operator envelopes. Do not mask short
		// transients.
		float const gain_speed { hq_fm && !volume_envelope ? 6000.f : 500.f };
		voice.gain
		    += (target - voice.gain) * CL::Math::min(1.f, gain_speed / rate);

		for (int ch { 0 }; ch < 2; ++ch) {
			float x {
				voice.filter.process(samples[ch], ch,
				    frame.filter == 4 ? 0 : frame.filter, frame.cutoff,
				    frame.filter == 4 ? 0 : frame.resonance, rate),
			};
			if (frame.filter == 4)
				x = voice.highpass.process(x, ch, 1, frame.resonance, 0, rate);
			x *= voice.gain;
			voice.tail[ch] = x * (frame.dry / 255.f);
			buses.dry[ch] += x * (frame.dry / 255.f);
			buses.chorus[ch] += x * (frame.chorus / 255.f);
			buses.delay[ch] += x * (frame.delay / 255.f);
			buses.reverb[ch] += x * (frame.reverb / 255.f);
		}
	}

	static constexpr unsigned effect_capacity { 65536 };
	static constexpr unsigned reverb_capacity { 8192 };

	struct EffectState {
		using EffectLine = CL::Array<CL::Array<float, 2>, effect_capacity>;
		EffectLine m_delay { }, m_chorus { };
		float m_comb[4][reverb_capacity][2] { };
		float m_allpass[2][reverb_capacity][2] { };
		float m_damping[4][2] { };
		unsigned m_effect_position { }, m_reverb_position { };
		double m_chorus_phase { };
	};

	static void process_effects(EffectState &state, MixBus const &buses,
	    u32 rate, double tempo, float &left, float &right)
	{
		unsigned echo {
			CL::Math::clamp<unsigned>(
			    unsigned(rate * 30.0 / tempo), 1, effect_capacity - 1),
		};
		unsigned echo_at {
			(state.m_effect_position + effect_capacity - echo)
			    % effect_capacity,
		};
		float echoes[2] { state.m_delay[echo_at][0],
			state.m_delay[echo_at][1] };
		float returns[2] { };
		constexpr double comb_times[] { .0297, .0371, .0411, .0437 };
		constexpr double allpass_times[] { .005, .0017 };

		for (int ch { 0 }; ch < 2; ++ch) {
			state.m_delay[state.m_effect_position][ch]
			    = buses.delay[ch] + echoes[1 - ch] * .35f;
			double const delay {
				rate
				    * (.013
				        + .003
				            * CL::Math::sin(
				                state.m_chorus_phase + ch * 3.141592653589793)),
			};
			unsigned whole {
				CL::Math::clamp<unsigned>(
				    unsigned(delay), 1, effect_capacity - 2),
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
			state.m_chorus[state.m_effect_position][ch] = buses.chorus[ch];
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
				state.m_damping[i][ch]
				    += .25f * (delayed - state.m_damping[i][ch]);
				state.m_comb[i][state.m_reverb_position][ch]
				    = buses.reverb[ch] + .75f * state.m_damping[i][ch];
				reverb += delayed * .25f;
			}

			for (int i { 0 }; i < 2; ++i) {
				unsigned length {
					CL::Math::clamp<unsigned>(unsigned(rate * allpass_times[i]),
					    1, reverb_capacity - 1),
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
		state.m_effect_position
		    = (state.m_effect_position + 1) % effect_capacity;
		state.m_reverb_position
		    = (state.m_reverb_position + 1) % reverb_capacity;
	}

	EffectState m_effects;
	CL::Option<CL::Box<EffectState>> m_preset_effects;
	float m_limiter_gain { 1.f };
	Instrument m_preset_instrument;
	Voice m_preset_voice;
	u8 m_preset_id { };
	bool m_preset_pending { };
	Voice m_note_voice;
	CL::Option<AppData::NotePreview> m_note_request;
	u32 m_note_frames { };
	SampleData m_preview;
	double m_preview_position { };
	float m_preview_gain { 1.f };
	bool m_preview_active { }, m_preview_releasing { };
	bool m_playing { };
	bool m_offline { };
	int m_last_song_row { };
	u64 m_tick { };
	double m_frames_to_tick { };
	PlaybackMode m_mode { PlaybackMode::Song };
	CL::Array<TrackState, ProjectData::tracks> m_tracks { };
	CL::Array<u8, ProjectData::tracks> m_instruments {
		255,
		255,
		255,
		255,
		255,
		255,
		255,
		255,
	};
	u64 m_event { };
	CL::Array<u64, 128> m_instrument_events { };
	CL::Array<u64, ProjectData::tracks> m_track_events { };
	CL::Array<DJFilter, ProjectData::tracks> m_dj_filters { };
	CL::Array<Voice, ProjectData::tracks> m_voices { };
	CL::Array<TableState, ProjectData::tracks> m_tables { };
};

} // namespace HexKit

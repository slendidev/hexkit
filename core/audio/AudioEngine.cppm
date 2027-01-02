module;

export module HexKit:AudioEngine;

import CommonLib;
import :AppData;
import :AudioProcessing;
import :Backend;
import :Instruments;
import :PlaybackVoice;
import :Sample;

export namespace HexKit {

class AudioEngine {
	using MixBus = AudioProcessing::MixBus;
	using DJFilter = AudioProcessing::DJFilter;
	using EffectState = AudioProcessing::EffectState;

	using Voice = PlaybackVoice;

	struct TrackState {
		bool active { }, stopped { };
		int song_row { }, section_start { }, chain_row { }, phrase_row { };
		ChainId chain;
		PhraseId phrase;
		double slide_start { }, slide_target { }, slide_elapsed { };
		int slide_ticks { };
		double pitch { }, row_phase { };
		u8 vibrato { }, ratchet { };
		int ratchet_index { };
		u32 random { 0x12345678 };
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
	explicit AudioEngine(InstrumentRegistry const &registry)
	{
		prepare(registry);
	}

	// Call outside render after registering an instrument type or changing
	// registries.
	void prepare(InstrumentRegistry const &registry)
	{
		m_audio_prepared = false;
		if (m_registry && m_registry != &registry) {
			for (auto &voice : m_voices.iter())
				voice.clear_processors();
			m_note_voice.clear_processors();
			m_preset_voice.clear_processors();
		}

		for (auto &voice : m_voices.iter())
			voice.prepare(registry);
		m_note_voice.prepare(registry);
		m_preset_voice.prepare(registry);
		m_registry = &registry;
		m_prepared_types = registry.size();
	}

	// Prepare outside render. Project data and pending previews must remain
	// unchanged until the corresponding buffer has been rendered.
	auto prepare_audio(AppData const &data, AudioBufferView buffer) -> bool
	{
		m_audio_prepared = false;
		if (&data.instrument_types != m_registry
		    || data.instrument_types.size() != m_prepared_types
		    || buffer.channels != 2 || !buffer.sample_rate)
			return false;

		auto const tempo { data.project.project_config.get_byte("tempo") };
		if (!tempo || !*tempo)
			return false;
		m_prepared_tempo = *tempo;

		for (auto &voice : m_voices.iter())
			voice.begin_sample_preparation();
		m_note_voice.begin_sample_preparation();
		m_preset_voice.begin_sample_preparation();

		usize max_notes { };
		if (m_playing) {
			auto remaining { m_frames_to_tick };
			double const tick_frames {
				buffer.sample_rate * 60.0 / (m_prepared_tempo * ticks_per_beat),
			};

			// Simulate tick timing only; stopping early can only reduce the
			// count.
			for (usize i { }; i < buffer.samples.size() / 2; ++i) {
				if (remaining <= 0) {
					// A GRV command may switch to one-tick rows during this
					// buffer.
					++max_notes;
					remaining += tick_frames;
				}
				remaining -= 1;
			}
		}

		bool ready { true };
		for (auto const &instrument : data.project.instruments.iter()) {
			for (auto &voice : m_voices.iter())
				ready &= voice.prepare_sample(instrument, max_notes);
			ready &= m_note_voice.prepare_sample(instrument, 1);
		}
		if (m_preset_pending || m_preset_voice.active())
			ready &= m_preset_voice.prepare_sample(m_preset_instrument, 1);

		for (auto &voice : m_voices.iter())
			voice.end_sample_preparation();
		m_note_voice.end_sample_preparation();
		m_preset_voice.end_sample_preparation();

		m_prepared_data = &data;
		m_prepared_frames = buffer.samples.size() / 2;
		m_prepared_rate = buffer.sample_rate;
		m_audio_prepared = ready;

		return ready;
	}

	void toggle(AppData &data, PlaybackRequest request)
	{
		prepare(data.instrument_types);
		m_playing = !m_playing;
		data.playing = m_playing;

		for (int i { 0 }; i < ProjectData::tracks; ++i) {
			m_voices[i].stop();
			m_tables[i] = { };
			m_instruments[i] = empty_value;
			data.playheads[i] = { };
		}

		if (m_playing) {
			m_mode = request.mode;
			m_tick = 0;
			m_row_tick = 0;
			m_groove_row = 0;
			m_groove_slot = 0;
			m_pending_groove = -1;
			m_frames_to_tick = 0;
			initialize_tracks(data, request);
			m_playing = false;

			for (auto const &track : m_tracks.iter())
				m_playing |= track.active;
			data.playing = m_playing;
		}
	}

	auto playing() const -> bool { return m_playing; }

	auto note_preview_active() const -> bool
	{
		return bool(m_note_request) || m_note_voice.active();
	}

	void preview_note(AppData::NotePreview note)
	{
		m_audio_prepared = false;
		m_note_request = note;
	}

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
		m_audio_prepared = false;
		m_preset_pending = false;
		if (m_preset_voice.active())
			release_voice(m_preset_instrument, m_preset_voice);
	}

	void stop_preset_preview()
	{
		m_audio_prepared = false;
		m_preset_pending = false;
		m_preset_effects = { };
		m_preset_voice.stop();
		m_preset_voice.reset_processor();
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
		auto const audio_prepared { m_audio_prepared };
		m_audio_prepared = false;
		if (!audio_prepared || m_prepared_data != &data
		    || buffer.samples.size() / 2 > m_prepared_frames
		    || buffer.sample_rate != m_prepared_rate)
			return 0;
		if (&data.instrument_types != m_registry
		    || data.instrument_types.size() != m_prepared_types)
			return 0;
		if (buffer.channels != 2 || !buffer.sample_rate)
			return 0;

		usize const frames { buffer.samples.size() / 2 };
		double const tempo { static_cast<double>(m_prepared_tempo) };

		if (!m_offline && m_note_request) {
			auto const note { *m_note_request };
			m_note_request = { };
			int pitch { note.note };
			if (note.instrument != empty_value
			    && data.project.instruments[note.instrument].transpose)
				pitch += data.project.transpose;
			m_note_voice.stop();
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
		m_master_dj_filter.configure(
		    data.project.master_dj_filter, buffer.sample_rate);

		for (int track { }; track < ProjectData::tracks; ++track) {
			auto const &channel { data.project.mixer[track] };
			solo |= channel.solo;
			m_dj_filters[track].configure(
			    channel.dj_filter, buffer.sample_rate);
		}

		for (usize i { 0 }; i < frames; ++i) {
			if (m_playing && m_frames_to_tick <= 0) {
				if (m_offline && m_row_tick == 0) {
					bool active { false };

					for (auto const &track : m_tracks.iter())
						active |= track.active;
					if (!active) {
						m_playing = false;
						data.playing = false;
						return i;
					}
				}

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

			if (m_playing) {
				m_frames_to_tick -= 1;
				advance_fast_tables(data, buffer.sample_rate);
			}
			MixBus buses;

			for (int track { }; track < ProjectData::tracks; ++track) {
				auto &voice { m_voices[track] };
				auto const &channel { data.project.mixer[track] };
				MixBus local;
				if (voice.active()) {
					if (m_playing)
						advance_pitch(data, track, buffer.sample_rate, tempo);
					render_voice(data, voice, buffer.sample_rate, tempo, local);
				} else
					for (int ch { }; ch < 2; ++ch) {
						auto const side {
							static_cast<AudioProcessing::AudioChannel>(ch)
						};
						voice.tail[ch] *= .99f;
						local.dry[side] += voice.tail[ch];
					}
				m_dj_filters[track].process(local);
				float const pan {
					(int(channel.pan) - 128)
					    / (channel.pan < 128 ? 128.f : 127.f),
				};
				float const gain {
					(m_stem_track >= 0
					        ? track != m_stem_track
					        : channel.mute || (solo && !channel.solo))
					    ? 0.f
					    : channel.volume / 255.f,
				};

				for (int ch { }; ch < 2; ++ch) {
					auto const side {
						static_cast<AudioProcessing::AudioChannel>(ch)
					};
					float const g {
						gain
						    * (ch == 0 ? 1.f - CL::Math::max(0.f, pan)
						               : 1.f + CL::Math::min(0.f, pan)),
					};
					buses.dry[side] += local.dry[side] * g;
					buses.chorus[side]
					    += local.chorus[side] * g * channel.chorus / 255.f;
					buses.delay[side]
					    += local.delay[side] * g * channel.delay / 255.f;
					buses.reverb[side]
					    += local.reverb[side] * g * channel.reverb / 255.f;
					if (!m_offline) {
						float const level {
							CL::Math::max(CL::Math::abs(local.dry[side]),
							    CL::Math::max(CL::Math::abs(local.chorus[side])
							            * channel.chorus / 255.f,
							        CL::Math::max(
							            CL::Math::abs(local.delay[side])
							                * channel.delay / 255.f,
							            CL::Math::abs(local.reverb[side])
							                * channel.reverb / 255.f)))
							    * g,
						};
						auto &peak { data.channel_peaks[track][ch] };
						peak = CL::Math::max(peak, level);
					}
				}
			}

			if (!m_offline && m_note_voice.active()) {
				MixBus audition;
				render_voice(
				    data, m_note_voice, buffer.sample_rate, tempo, audition);
				float const fade {
					CL::Math::min(1.f,
					    float(m_note_frames) / (buffer.sample_rate * .01f)),
				};

				for (int ch { }; ch < 2; ++ch) {
					auto const side {
						static_cast<AudioProcessing::AudioChannel>(ch)
					};
					buses.dry[side] += audition.dry[side] * fade;
				}
				if (m_note_frames && --m_note_frames == 0)
					m_note_voice.stop();
			}

			float left { buses.dry[AudioProcessing::AudioChannel::Left] };
			float right { buses.dry[AudioProcessing::AudioChannel::Right] };
			AudioProcessing::process_effects(
			    m_effects, buses, buffer.sample_rate, tempo, left, right);
			if (!m_offline && m_preset_effects) {
				MixBus audition;
				if (m_preset_voice.active())
					render_voice(data, m_preset_voice, buffer.sample_rate,
					    tempo, audition, &m_preset_instrument);
				left += audition.dry[AudioProcessing::AudioChannel::Left];
				right += audition.dry[AudioProcessing::AudioChannel::Right];
				AudioProcessing::process_effects(**m_preset_effects, audition,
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

			MixBus master;
			master.dry[AudioProcessing::AudioChannel::Left] = left;
			master.dry[AudioProcessing::AudioChannel::Right] = right;
			m_master_dj_filter.process(master);
			left = master.dry[AudioProcessing::AudioChannel::Left];
			right = master.dry[AudioProcessing::AudioChannel::Right];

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
			    = voice.active() ? voice.note : empty_value;
		}

		return frames;
	}

	static auto export_target(
	    AppData const &data, CL::Path const &directory, bool stems) -> CL::Path
	{
		auto const name { data.project.name_without_empty_cells() };
		auto const filename { stems ? CL::format("{}-stems", name.view())
			                        : CL::format("{}.wav", name.view()) };
		auto target { directory };
		target.push(CL::PathView(filename.view()));
		return target;
	}

	static auto export_wav(AppData &data, CL::Path const &directory,
	    int stem_track = -1, bool overwrite = false) -> bool
	{
		int last { -1 };

		for (int row { 0 }; row < ProjectData::song_rows; ++row)
			for (auto const &chain : data.project.song[row].iter())
				if (chain.value != empty_value)
					last = row;
		if (last < 0 || !data.project.project_config.get_byte("tempo").unwrap())
			return false;

		auto target { stem_track < 0 ? export_target(data, directory, false)
			                         : CL::Path(directory) };
		if (stem_track >= 0) {
			auto const filename { CL::format(
				"channel-{}.wav", stem_track + 1) };
			target.push(CL::PathView(filename.view()));
		}
		auto file { overwrite
			    ? CL::fs::OpenOptions { }.write().create().truncate().open(
			          target.view())
			    : CL::fs::OpenOptions { }.write().create_new().open(
			          target.view()) };
		if (file.is_err())
			return false;

		constexpr u32 rate { 48000 };
		StereoWavWriter writer { *file, rate };
		bool ok { writer.good() };
		CL::Box<AudioEngine> engine { data.instrument_types };
		engine->m_offline = true;
		engine->m_stem_track = stem_track;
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
			AudioBufferView const buffer {
				.samples = CL::Span<float> { samples, 2048 },
				.sample_rate = rate,
				.channels = 2,
			};
			if (!engine->prepare_audio(data, buffer)) {
				ok = false;
				break;
			}
			auto const frames { engine->render(data, buffer) };
			ok = write_frames(frames);
		}

		for (auto &voice : engine->m_voices.iter())
			release_voice(data, voice);
		for (usize remaining { rate * 2 }; ok && remaining;) {
			usize const frames { CL::Math::min<usize>(remaining, 1024) };
			AudioBufferView const buffer {
				.samples = CL::Span<float> { samples, frames * 2 },
				.sample_rate = rate,
				.channels = 2,
			};
			if (!engine->prepare_audio(data, buffer)) {
				ok = false;
				break;
			}
			engine->render(data, buffer);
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

	static auto export_stems(AppData &data, CL::Path const &directory,
	    bool overwrite = false) -> bool
	{
		auto const target { export_target(data, directory, true) };
		if (CL::fs::make_dir(target.view()).is_err()
		    && (!overwrite || CL::fs::read_dir(target.view()).is_err()))
			return false;

		for (int track { }; track < ProjectData::tracks; ++track)
			if (!export_wav(data, target, track, overwrite))
				return false;
		return true;
	}

private:
	void process_phrase_note(AppData const &data, TrackState &state,
	    PhraseStep const &step, int track, u32 rate, bool &triggered)
	{
		if (step.instrument.value != empty_value)
			m_instruments[track] = step.instrument.value;

		if (step.note == note_off) {
			auto &voice { m_voices[track] };
			state.slide_ticks = 0;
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
		auto &voice { m_voices[track] };
		state.slide_ticks = 0;
		for (auto const &fx : step.effects.iter()) {
			if ((fx.id == effect_slide || fx.id == effect_legato)
			    && voice.active() && !voice.releasing() && voice.processor()
			    && voice.instrument == id && voice.note <= 127) {
				m_tables[track].base_note = note;
				if (step.velocity != empty_value)
					voice.velocity = velocity;
				if (fx.id == effect_legato) {
					state.pitch = note;
					set_voice_note(data, voice, note, rate);
				} else
					start_slide(state, state.pitch, note,
					    fx.parameter ? fx.parameter : ticks_per_row);
				return;
			}
		}
		state.pitch = note;
		trigger(data, m_voices[track], id, note, velocity, rate);
		if (id != empty_value && m_voices[track].active()) {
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

	static void set_voice_note(
	    AppData const &data, Voice &voice, int note, u32 rate)
	{
		if (!voice.active() || !voice.processor()
		    || voice.instrument == empty_value)
			return;
		auto const midi { MidiNote::from_int(CL::Math::clamp(note, 0, 127)) };
		voice.note = midi->value();
		voice.processor()->set_note(
		    data.project.instruments[voice.instrument].parameters, *midi, rate);
	}

	static void start_slide(TrackState &state, double from, int to, int ticks)
	{
		state.slide_start = from;
		state.slide_target = CL::Math::clamp(to, 0, 127);
		state.slide_ticks = ticks;
		state.slide_elapsed = 0;
	}

	void advance_pitch(AppData const &data, int track, u32 rate, double tempo)
	{
		auto &state { m_tracks[track] };
		auto &voice { m_voices[track] };
		if (!state.active || voice.releasing() || !voice.processor())
			return;

		double const dt { tempo * ticks_per_beat / (60.0 * rate) };
		state.row_phase += dt / m_current_row_ticks;
		if (state.ratchet > 1 && state.row_phase < 1.0) {
			int const index { int(state.row_phase * state.ratchet) };
			if (index > state.ratchet_index) {
				state.ratchet_index = index;
				trigger(data, voice, voice.instrument, int(state.pitch + .5),
				    voice.velocity, rate);
			}
		}

		bool const sliding { state.slide_ticks != 0 };
		if (sliding) {
			state.slide_elapsed += dt;
			double const fraction {
				CL::Math::min(1.0, state.slide_elapsed / state.slide_ticks),
			};
			state.pitch = state.slide_start
			    + (state.slide_target - state.slide_start) * fraction;
			if (fraction >= 1.0)
				state.slide_ticks = 0;
		}

		if (sliding || state.vibrato) {
			double const offset {
				(state.vibrato & 15) / 8.0
				    * CL::Math::sin(state.row_phase * (state.vibrato >> 4)
				        * 6.283185307179586),
			};
			voice.note = static_cast<u8>(
			    CL::Math::clamp(state.pitch + .5, 0.0, 127.0));
			voice.processor()->set_pitch(
			    data.project.instruments[voice.instrument].parameters,
			    CL::Math::clamp(state.pitch + offset, 0.0, 127.0), rate);
		}
	}

	static void release_voice(AppData const &data, Voice &voice)
	{
		voice.release_voice(data);
	}

	static void release_voice(Instrument const &instrument, Voice &voice)
	{
		voice.release_voice(instrument);
	}

	void trigger(AppData const &data, Voice &voice, u8 id, int note,
	    u8 velocity, u32 rate, bool publish = true,
	    Instrument const *override_instrument = nullptr)
	{
		auto const instrument_id { PlayableInstrumentId::from_byte(id) };
		auto const midi_note { MidiNote::from_int(note) };
		if (!instrument_id || !midi_note)
			return;

		voice.trigger(data, *instrument_id, *midi_note, velocity, rate, publish,
		    override_instrument, [&](u8 instrument, Voice &current) {
			    ++m_event;
			    if (instrument < 128)
				    m_instrument_events[instrument] = m_event;
			    for (usize i { }; i < m_voices.size(); ++i)
				    if (&m_voices[i] == &current)
					    m_track_events[i] = m_event;
		    });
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
		if (m_row_tick == 0) {
			m_current_row_ticks
			    = data.project.groove_ticks(m_groove_slot, m_groove_row);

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
					m_voices[track].stop();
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

				state.row_phase = 0;
				state.ratchet_index = 0;
				if (state.vibrato && m_voices[track].active()
				    && m_voices[track].processor())
					m_voices[track].processor()->set_pitch(
					    data.project.instruments[m_voices[track].instrument]
					        .parameters,
					    state.pitch, rate);
				state.vibrato = state.ratchet = 0;
				bool play_note { true };
				for (auto const &fx : step.effects.iter()) {
					if (fx.id == effect_probability && step.note <= 127) {
						state.random = state.random * 1664525u + 1013904223u;
						play_note &= fx.parameter == 255
						    || (state.random >> 24) < fx.parameter;
					}
					if (fx.id == effect_groove
					    && fx.parameter < ProjectData::groove_count)
						m_pending_groove = fx.parameter;
					if (fx.id == effect_vibrato)
						state.vibrato = fx.parameter;
					if (fx.id == effect_ratchet)
						state.ratchet = fx.parameter;
				}
				if (play_note)
					process_phrase_note(
					    data, state, step, track, rate, triggered[track]);
				if (!play_note || step.note > 127)
					state.ratchet = 0;
				for (auto const &effect : step.effects.iter()) {
					auto &voice { m_voices[track] };
					if (effect.id == effect_volume)
						voice.velocity
						    = CL::Math::min<u8>(effect.parameter, 127);
					else if ((effect.id == effect_pitch_up
					             || effect.id == effect_pitch_down)
					    && voice.active() && !voice.releasing()
					    && voice.note <= 127) {
						int delta { effect.parameter };
						if (effect.id == effect_pitch_down)
							delta = -delta;
						start_slide(state, state.pitch,
						    int(state.pitch + .5) + delta, m_current_row_ticks);
						m_tables[track].base_note = state.slide_target;
					} else
						apply_parameter_effect(voice, effect);
				}

				advance_track(data, state, track);
			}
		}

		for (int track { 0 }; track < ProjectData::tracks; ++track) {
			auto &state { m_tables[track] };
			if (triggered[track] || !m_voices[track].active()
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
		if (++m_row_tick >= m_current_row_ticks) {
			m_row_tick = 0;
			if (m_pending_groove >= 0) {
				m_groove_slot = static_cast<unsigned>(m_pending_groove);
				m_pending_groove = -1;
				m_groove_row = 0;
			} else
				++m_groove_row;
		}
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
		if (step.transpose_set && voice.processor()) {
			int const note {
				CL::Math::clamp(
				    state.base_note + int(static_cast<i8>(step.transpose)), 0,
				    127),
			};
			auto const midi_note { MidiNote::from_int(note) };
			voice.note = midi_note->value();
			if (!m_tracks[track].slide_ticks)
				m_tracks[track].pitch = note;
			voice.processor()->set_note(
			    instrument.parameters, *midi_note, rate);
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
		if (!voice.active() || !voice.processor()
		    || effect.id < effect_parameter_base
		    || effect.id >= effect_parameter_limit)
			return;
		voice.processor()->set_parameter_automation(
		    effect.id - effect_parameter_base, effect.parameter);
	}

	void refresh_table_playheads(AppData &data) const
	{
		for (int track { 0 }; track < ProjectData::tracks; ++track) {
			auto &head { data.playheads[track] };
			auto const &table { m_tables[track] };
			head.table_active
			    = m_voices[track].active() && table.instrument != empty_value;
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
			if (!m_voices[track].active() || state.instrument == empty_value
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

	void render_voice(AppData const &data, Voice &voice, u32 rate, double tempo,
	    MixBus &buses, Instrument const *override_instrument = nullptr)
	{
		voice.render_voice(data, rate, tempo, buses, m_instrument_events,
		    m_track_events, override_instrument);
	}

	AppData const *m_prepared_data { };
	usize m_prepared_frames { };
	u32 m_prepared_rate { };
	u8 m_prepared_tempo { };
	bool m_audio_prepared { };

	InstrumentRegistry const *m_registry { };
	usize m_prepared_types { };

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
	int m_stem_track { -1 };
	int m_last_song_row { };
	u64 m_tick { }, m_groove_row { };
	unsigned m_groove_slot { };
	int m_pending_groove { -1 };
	int m_row_tick { }, m_current_row_ticks { 6 };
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
	DJFilter m_master_dj_filter;
	CL::Array<Voice, ProjectData::tracks> m_voices { };
	CL::Array<TableState, ProjectData::tracks> m_tables { };
};

} // namespace HexKit

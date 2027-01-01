export module HexKit:PlaybackVoice;

import CommonLib;
import :AppData;
import :AudioProcessing;
import :Instruments;

export namespace HexKit {

struct PlaybackVoice {
	using Filter = AudioProcessing::Filter;

	enum class Lifecycle { Inactive, Playing, Releasing, ProcessorReleasing };

	auto active() const -> bool { return lifecycle != Lifecycle::Inactive; }

	auto releasing() const -> bool
	{
		return lifecycle == Lifecycle::Releasing
		    || lifecycle == Lifecycle::ProcessorReleasing;
	}

	void stop() { lifecycle = Lifecycle::Inactive; }

	void prepare(InstrumentRegistry const &registry)
	{
		while (m_processors.size() < registry.size())
			m_processors.push(registry[m_processors.size()].create_voice());
	}

	void begin_sample_preparation()
	{
		for (auto &processor : m_processors.iter())
			processor->begin_sample_preparation();
	}

	auto prepare_sample(Instrument const &instrument, usize max_notes) -> bool
	{
		if (instrument.type >= m_processors.size())
			return true;
		return m_processors[instrument.type]->prepare_sample(
		    instrument.sample, max_notes);
	}

	void end_sample_preparation()
	{
		for (auto &processor : m_processors.iter())
			processor->end_sample_preparation();
	}

	void clear_processors()
	{
		stop();
		reset_processor();
		m_processors.clear();
	}

	auto processor() -> InstrumentVoice *
	{
		return m_processor_type ? m_processors[*m_processor_type].get()
		                        : nullptr;
	}

	void reset_processor()
	{
		if (auto *current { processor() })
			current->reset();
		m_processor_type = { };
	}

	void release_voice(AppData const &data)
	{
		if (this->active() && !this->releasing())
			release_voice(data.project.instruments[this->instrument]);
	}

	void release_voice(Instrument const &instrument)
	{
		if (!this->active() || this->releasing())
			return;

		auto const processor_releasing {
			processor() && processor()->release(),
		};
		bool adsr { false };
		for (auto const &mod : instrument.mods.iter())
			adsr |= mod.type == static_cast<u8>(ModType::Adsr);

		if (adsr || processor_releasing) {
			this->lifecycle = processor_releasing
			    ? Lifecycle::ProcessorReleasing
			    : Lifecycle::Releasing;
			this->release_age = 0;
			this->mod_countdown = 0;
		} else {
			this->stop();
		}
	}

	template<typename Publish>
	void trigger(AppData const &data, PlayableInstrumentId instrument_id,
	    MidiNote midi_note, u8 velocity, u32 rate, bool publish,
	    Instrument const *override_instrument, Publish publish_event)
	{
		auto const id { instrument_id.value() };
		auto const note { midi_note.value() };
		auto const &instrument { override_instrument
			    ? *override_instrument
			    : data.project.instruments[id] };
		if (instrument.type >= data.instrument_types.size()
		    || instrument.type >= m_processors.size()) {
			this->stop();
			return;
		}

		if (!m_processor_type || *m_processor_type != instrument.type) {
			reset_processor();
			m_processor_type = CL::Option<usize> { instrument.type };
			processor()->reset();
		}

		bool const same_instrument { this->active() && this->instrument == id };
		this->instrument = id;
		this->velocity = velocity;
		this->note = note;
		this->gain = 0.f;
		this->mod_age = 0;
		this->lifecycle = Lifecycle::Playing;
		this->release_age = 0;
		this->age = { };
		this->previous = { };
		this->release_level = { };

		for (usize i { }; i < 4; ++i) {
			if (!same_instrument || instrument.mods[i].type != 4
			    || instrument.mods[i].trigger != 0) {
				this->phase[i] = 0;
				this->cycle[i] = 0;
				this->random_value[i] = 0;
			}
		}

		if (publish)
			publish_event(id, *this);

		++this->mod_seed;
		this->mod_countdown = 0;
		this->mod_values = { };
		if (!processor()->trigger(
		        instrument.parameters, instrument.sample, midi_note, rate))
			this->stop();
	}

	void update_mods(Instrument const &instrument, u32 rate, double tempo,
	    CL::Array<u64, 128> const &instrument_events,
	    CL::Array<u64, ProjectData::tracks> const &track_events)
	{
		double const dt { tempo * ticks_per_beat / (60.0 * rate) };
		auto const was_releasing { this->releasing() };
		if (this->mod_countdown == 0) {
			this->mod_countdown = 32;
			this->mod_values = { };
			this->velocity_takeover = false;
			auto const prior { this->previous };
			bool release_done { this->releasing() };

			for (usize i { }; i < 4; ++i) {
				auto const &m { instrument.mods[i] };
				if (!m.type) {
					this->previous[i] = 0;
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
				double t { this->age[i] }, v { }, amount { m.depth / 255.0 };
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
					if (this->releasing()) {
						v = this->release_level[i]
						    * (1 - ramp(this->release_age, m.release));
						release_done &= this->release_age >= m.release;
					} else {
						v = t < m.attack ? ramp(t, m.attack)
						                 : 1
						        - (1 - m.sustain / 255.0)
						            * ramp(t - m.attack, m.decay);
						this->release_level[i] = v;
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
						m.source < 128 ? instrument_events[m.source]
						               : track_events[m.source - 128],
					};
					if (event != this->source_event[i]) {
						this->source_event[i] = event;
						this->age[i] = t = 0;
					}

					v = event ? ahd(t, m.attack, m.hold, m.decay) : 0;
					amount = (int(m.depth) - 128) / 128.0;
					break;
				}
				case ModType::Tracking: {
					double const input {
						double(m.source ? this->velocity : this->note),
					};
					v = m.low == m.high ? double(input >= m.high)
					                    : CL::Math::clamp((input - m.low)
					                              / (int(m.high) - int(m.low)),
					                          0.0, 1.0);
					amount = 1;
					this->velocity_takeover |= m.source == 2;
					break;
				}
				case ModType::Lfo: {
					auto const period {
						double(CL::Math::max(1, int(m.frequency)))
						    * (m.oscillator >= 10 ? 1 : ticks_per_row),
					};
					double &cycles { this->phase[i] };
					cycles += dt * 32 * speed / period;
					double phase { cycles - CL::Math::floor(cycles) };
					if (cycles >= 1 && m.trigger >= 2)
						phase = m.trigger == 2 ? 1 : 0;
					u64 cycle { static_cast<u64>(cycles) };
					if (cycle != this->cycle[i]) {
						CL::Random rng { this->mod_seed + cycle * 4 + i };
						double const r { rng.unit() };
						this->random_value[i] = m.oscillator % 10 == 9
						    ? CL::Math::clamp(
						          this->random_value[i] + r - .5, 0.0, 1.0)
						    : r;
						this->cycle[i] = cycle;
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
						v = this->random_value[i];
						break;
					}

					amount = (int(m.depth) - 128) / 128.0;
					v = 2 * v - 1;
					break;
				}
				default:
					break;
				}

				this->age[i] += dt * 32 * speed;
				this->previous[i] = v * amount * scale;
				if (m.target < 8)
					this->mod_values[m.target]
					    += static_cast<float>(this->previous[i]);
			}

			if (processor()) {
				ParameterModulations modulations { };
				for (usize slot { }; slot < modulations.size(); ++slot) {
					auto const &mod { instrument.mods[slot] };
					if (mod.type
					    && mod.target >= instrument_parameter_modulation_base
					    && usize(mod.target
					           - instrument_parameter_modulation_base)
					        < instrument.parameters.size()) {
						modulations[slot].target
						    = mod.target - instrument_parameter_modulation_base;
						modulations[slot].amount = float(this->previous[slot]);
					}
				}
				processor()->set_parameter_modulation(modulations);
			}
			if (release_done
			    && this->lifecycle != Lifecycle::ProcessorReleasing)
				this->stop();
		}
		--this->mod_countdown;
		if (was_releasing)
			this->release_age += dt;
	}

	void render_voice(AppData const &data, u32 rate, double tempo,
	    AudioProcessing::MixBus &buses,
	    CL::Array<u64, 128> const &instrument_events,
	    CL::Array<u64, ProjectData::tracks> const &track_events,
	    Instrument const *override_instrument = nullptr)
	{
		auto const &instrument {
			override_instrument ? *override_instrument
			                    : data.project.instruments[this->instrument],
		};
		if (!m_processor_type || *m_processor_type != instrument.type) {
			this->stop();
			return;
		}

		update_mods(instrument, rate, tempo, instrument_events, track_events);
		InstrumentFrame frame;
		if (this->active()
		    && !processor()->render(instrument.parameters, rate, frame))
			this->stop();
		auto mod {
			[&](ModTarget target) {
			    return this->mod_values[static_cast<usize>(target)];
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
		bool const fast_gain {
			processor()->needs_fast_gain(instrument.parameters),
		};
		float target {
			(this->velocity_takeover
			        ? 1.f
			        : CL::Math::min<unsigned>(this->velocity, 127) / 127.f)
			    * (fast_gain ? .8f : .5f),
		};
		bool volume_envelope { false };

		for (auto const &m : instrument.mods.iter())
			volume_envelope |= m.target == 0 && m.type >= 1 && m.type <= 3;

		target *= CL::Math::clamp(
		    (volume_envelope ? 0.f : 1.f) + mod(ModTarget::Volume), 0.f, 2.f);

		float const gain_speed {
			fast_gain && !volume_envelope ? 6000.f : 500.f,
		};
		this->gain
		    += (target - this->gain) * CL::Math::min(1.f, gain_speed / rate);

		for (int ch { 0 }; ch < 2; ++ch) {
			auto const side { static_cast<AudioProcessing::AudioChannel>(ch) };
			float x {
				this->filter.process(samples[ch], side,
				    frame.filter == FilterMode::LowpassHighpass
				        ? FilterMode::Lowpass
				        : frame.filter,
				    frame.cutoff,
				    frame.filter == FilterMode::LowpassHighpass
				        ? 0
				        : frame.resonance,
				    rate),
			};
			if (frame.filter == FilterMode::LowpassHighpass)
				x = this->highpass.process(
				    x, side, FilterMode::Highpass, frame.resonance, 0, rate);

			x *= this->gain;
			this->tail[ch] = x * (frame.dry / 255.f);
			buses.dry[side] += x * (frame.dry / 255.f);
			buses.chorus[side] += x * (frame.chorus / 255.f);
			buses.delay[side] += x * (frame.delay / 255.f);
			buses.reverb[side] += x * (frame.reverb / 255.f);
		}
	}

	u8 instrument { empty_value }, velocity { 127 }, note { empty_value };
	Filter filter, highpass;
	float gain { };
	double mod_age { }, release_age { };
	bool velocity_takeover { };
	CL::Array<double, 4> phase { }, age { }, release_level { }, previous { },
	    random_value { };
	CL::Array<u64, 4> cycle { }, source_event { };
	u64 mod_seed { };
	unsigned mod_countdown { };
	CL::Array<float, static_cast<usize>(ModTarget::Count)> mod_values { };
	float tail[2] { };

private:
	CL::ArrayList<CL::Box<InstrumentVoice>> m_processors;
	CL::Option<usize> m_processor_type;
	Lifecycle lifecycle { Lifecycle::Inactive };
};
}

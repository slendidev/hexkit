#include "PrismSynthDSP.h"

#include "plaits/dsp/voice.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <new>

namespace HexKit {

struct PrismSynthDSP::State {
	// Engines share this arena through the upstream allocator.
	alignas(std::max_align_t) std::array<unsigned char, 65536> arena { };

	plaits::Voice voice;
	std::array<plaits::Voice::Frame, plaits::kBlockSize> block { };
	std::size_t cursor = block.size();
	bool gate = false;
	bool pending = false;
	bool last_trigger = false;
	Frame filtered { };
	Frame filter_stage { };
	float filter_alpha = 1.0f;
	double phase = 0;
	bool primed = false;
	Frame previous { }, next { };

	State()
	{
		stmlib::BufferAllocator allocator(arena.data(), arena.size());
		voice.Init(&allocator);
	}

	Frame pull(Controls const &c)
	{
		if (cursor == block.size()) {
			plaits::Patch p { };
			p.engine = std::clamp(c.engine, 0, engine_count - 1);
			p.note = c.note;
			p.harmonics = std::clamp(c.harmonics, 0.0f, 1.0f);
			p.timbre = std::clamp(c.timbre, 0.0f, 1.0f);
			p.morph = std::clamp(c.morph, 0.0f, 1.0f);
			p.decay = std::clamp(c.decay, 0.0f, 1.0f);
			p.lpg_colour = std::clamp(c.colour, 0.0f, 1.0f);

			plaits::Modulations m { };
			m.trigger_patched = true;
			// Ensure a retrigger has a low block before the next rising edge.
			if (!(pending && last_trigger)) {
				m.trigger = (gate || pending) ? 1.0f : 0.0f;
				pending = false;
			}
			last_trigger = m.trigger > 0.0f;
			voice.Render(p, m, block.data(), block.size());
			cursor = 0;
		}

		auto const f = block[cursor++];
		Frame const raw { f.out / 32768.0f, f.aux / 32768.0f };
		// Two cascaded low-pass poles before decimation.
		filter_stage.main += filter_alpha * (raw.main - filter_stage.main);
		filter_stage.aux += filter_alpha * (raw.aux - filter_stage.aux);
		filtered.main += filter_alpha * (filter_stage.main - filtered.main);
		filtered.aux += filter_alpha * (filter_stage.aux - filtered.aux);
		return filtered;
	}
};

PrismSynthDSP::PrismSynthDSP()
    : state_(new State { })
{
}
PrismSynthDSP::~PrismSynthDSP() { delete state_; }

void PrismSynthDSP::reset()
{
	state_->~State();
	::new (static_cast<void *>(state_)) State { };
}
void PrismSynthDSP::trigger()
{
	auto &s = *state_;
	s.gate = true;
	s.pending = true;
}
void PrismSynthDSP::release() { state_->gate = false; }

auto PrismSynthDSP::render(Controls const &c, double rate)
    -> PrismSynthDSP::Frame
{
	if (!std::isfinite(rate) || rate < 1000.0)
		return { };

	auto &s = *state_;
	s.filter_alpha = rate < plaits::kCorrectedSampleRate
	    ? static_cast<float>(1.0
	          - std::exp(-2.0 * 3.141592653589793 * 0.35 * rate
	              / plaits::kCorrectedSampleRate))
	    : 1.0f;

	if (!s.primed) {
		s.previous = s.pull(c);
		s.next = s.pull(c);
		s.primed = true;
	}

	while (s.phase >= 1.0) {
		s.previous = s.next;
		s.next = s.pull(c);
		s.phase -= 1.0;
	}

	float const t = static_cast<float>(s.phase);
	Frame const result {
		s.previous.main + t * (s.next.main - s.previous.main),
		s.previous.aux + t * (s.next.aux - s.previous.aux),
	};

	// Match upstream's hardware pitch correction.
	s.phase += plaits::kCorrectedSampleRate / rate;
	return result;
}

} // namespace HexKit

module;

#define DR_WAV_NO_STDIO
#include "../../third_party/TinySoundFont/tsf.h"
#include "../../third_party/dr_libs/dr_wav.h"

export module HexKit:Sample;

import CommonLib;

namespace HexKit {

struct WavStream {
	CL::fs::File &file;
	bool failed { };
};

static auto wav_read(void *context, void *output, size_t count) -> size_t
{
	auto &input { *static_cast<WavStream *>(context) };
	auto *bytes { static_cast<char *>(output) };
	size_t total { };

	while (total < count) {
		auto result {
			input.file.read(CL::Span<char>(bytes + total, count - total)),
		};
		if (result.is_err()) {
			input.failed = true;
			break;
		}

		if (*result == 0)
			break;

		total += *result;
	}

	return total;
}

static auto wav_write(void *context, void const *source, size_t count) -> size_t
{
	auto &output { *static_cast<WavStream *>(context) };
	if (!output.failed
	    && output.file
	        .write_all(
	            CL::Span<char const>(static_cast<char const *>(source), count))
	        .is_ok())
		return count;

	output.failed = true;
	return 0;
}

static auto wav_seek(void *context, int offset, drwav_seek_origin origin)
    -> drwav_bool32
{
	auto &stream { *static_cast<WavStream *>(context) };
	auto from { CL::fs::SeekFrom::Current };
	if (origin == DRWAV_SEEK_SET)
		from = CL::fs::SeekFrom::Start;
	else if (origin == DRWAV_SEEK_END)
		from = CL::fs::SeekFrom::End;

	if (stream.file.seek(offset, from).is_ok())
		return DRWAV_TRUE;

	stream.failed = true;
	return DRWAV_FALSE;
}

} // namespace HexKit

export namespace HexKit {

struct SampleData {
	CL::ArrayList<float> frames; // Interleaved stereo.
	CL::ArrayList<char> soundfont;
	u32 sample_rate { };
	u64 generation { };
	auto size() const -> usize { return frames.size() / 2; }
};

// Decode into a temporary so failures leave the previous sample untouched.
auto load_wav(CL::PathView path, SampleData &out) -> bool
{
	auto opened { CL::fs::File::open(path) };
	if (opened.is_err())
		return false;

	auto length { opened->seek(0, CL::fs::SeekFrom::End) };
	if (length.is_err() || *length < 12 || *length > 512 * 1024 * 1024
	    || opened->seek(0).is_err())
		return false;

	WavStream input { *opened };
	drwav wav { };
	if (!drwav_init(&wav, wav_read, wav_seek, nullptr, &input, nullptr))
		return false;

	SampleData sample;
	bool ok {
		wav.dataChunkDataPos <= *length
		    && wav.dataChunkDataSize <= *length - wav.dataChunkDataPos
		    && (wav.channels == 1 || wav.channels == 2) && wav.sampleRate != 0
		    && wav.totalPCMFrameCount != 0
		    && wav.totalPCMFrameCount
		        <= static_cast<usize>(-1) / (2 * sizeof(float)),
	};
	if (ok) {
		sample.sample_rate = wav.sampleRate;
		usize const frame_count { static_cast<usize>(wav.totalPCMFrameCount) };
		ok = sample.frames.reserve(frame_count * 2).is_ok();
		if (ok) {
			for (usize i { 0 }; i < frame_count * 2; ++i)
				sample.frames.push(0.f);
			if (wav.channels == 2) {
				ok = drwav_read_pcm_frames_f32(
				         &wav, frame_count, sample.frames.data())
				    == frame_count;
			} else {
				float mono[4096];
				usize offset { };

				while (offset < frame_count) {
					usize const count {
						CL::Math::min<usize>(4096, frame_count - offset),
					};
					if (drwav_read_pcm_frames_f32(&wav, count, mono) != count) {
						ok = false;
						break;
					}

					for (usize i { 0 }; i < count; ++i) {
						sample.frames[2 * (offset + i)] = mono[i];
						sample.frames[2 * (offset + i) + 1] = mono[i];
					}

					offset += count;
				}
			}

			if (ok) {
				for (usize i { 0 }; i < sample.frames.size(); ++i) {
					float const value { sample.frames[i] };
					sample.frames[i] = CL::Math::isfinite(value)
					    ? CL::Math::clamp(value, -1.f, 1.f)
					    : 0.f;
				}
			}
		}
	}

	drwav_uninit(&wav);
	if (!ok || input.failed)
		return false;

	sample.generation = out.generation + 1;
	out = CL::move(sample);

	return true;
}

auto load_soundfont(CL::PathView path, SampleData &out) -> bool
{
	auto opened { CL::fs::File::open(path) };
	if (opened.is_err())
		return false;
	auto length { opened->seek(0, CL::fs::SeekFrom::End) };
	if (length.is_err() || *length < 12 || *length > 512 * 1024 * 1024
	    || opened->seek(0).is_err())
		return false;
	SampleData sample;
	if (sample.soundfont.reserve(*length).is_err())
		return false;
	char buffer[4096];
	while (sample.soundfont.size() < *length) {
		auto const count { CL::Math::min<usize>(
			sizeof(buffer), *length - sample.soundfont.size()) };
		auto read { opened->read(CL::Span<char>(buffer, count)) };
		if (read.is_err() || !*read)
			return false;
		for (usize i { }; i < *read; ++i)
			sample.soundfont.push(buffer[i]);
	}
	auto *font { tsf_load_memory(
		sample.soundfont.data(), static_cast<int>(sample.soundfont.size())) };
	if (!font)
		return false;
	tsf_close(font);
	sample.generation = out.generation + 1;
	out = CL::move(sample);
	return true;
}

class StereoWavWriter {
public:
	StereoWavWriter(CL::fs::File &file, u32 rate)
	    : m_stream { file }
	{
		drwav_data_format const format {
			.container = drwav_container_riff,
			.format = DR_WAVE_FORMAT_PCM,
			.channels = 2,
			.sampleRate = rate,
			.bitsPerSample = 16,
		};
		m_open = drwav_init_write(
		    &m_wav, &format, wav_write, wav_seek, &m_stream, nullptr);
	}

	StereoWavWriter(StereoWavWriter const &) = delete;
	auto operator=(StereoWavWriter const &) -> StereoWavWriter & = delete;
	~StereoWavWriter()
	{
		if (m_open)
			(void)finish();
	}

	auto good() const -> bool { return m_open && !m_stream.failed; }

	auto write(CL::Span<i16 const> samples) -> bool
	{
		if (!good() || samples.size() % 2)
			return false;

		// RIFF stores the data size plus 36 header bytes in a 32-bit field.
		constexpr u64 max_data_size { 0xffffffffu - 36 };
		if (samples.size() > (max_data_size - m_wav.dataChunkDataSize) / 2)
			return false;

		auto const frames { samples.size() / 2 };
		return drwav_write_pcm_frames(&m_wav, frames, samples.data()) == frames
		    && good();
	}

	auto finish() -> bool
	{
		if (!m_open)
			return false;

		m_open = false;
		return drwav_uninit(&m_wav) == DRWAV_SUCCESS && !m_stream.failed;
	}

private:
	WavStream m_stream;
	drwav m_wav { };
	bool m_open { };
};

} // namespace HexKit

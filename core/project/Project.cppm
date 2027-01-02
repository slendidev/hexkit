export module HexKit:Project;

import CommonLib;
import :AppData;
import :Instruments;
import :Sample;

export namespace HexKit {

namespace ProjectIO {

inline constexpr char magic[] { 'H', 'K', 'P', 'R' };
inline constexpr u8 current_version { 4 };

struct Writer {
	CL::ArrayList<char> &bytes;
	bool reading { false };
	bool ok { true };
	u8 version { current_version };

	void byte(u8 &v) { bytes.push(static_cast<char>(v)); }

	void text(CL::String &v, usize max)
	{
		if (v.size() > max || v.size() > 0xffff) {
			ok = false;
			return;
		}

		u8 lo { static_cast<u8>(v.size()) };
		u8 hi { static_cast<u8>(v.size() >> 8) };
		byte(lo);
		byte(hi);

		for (usize i { }; i < v.size(); ++i)
			bytes.push(v.data()[i]);
	}
};

struct Reader {
	CL::Span<char const> bytes;
	usize position { };
	u8 version { current_version };
	bool reading { true };
	bool ok { true };

	void byte(u8 &v)
	{
		if (position >= bytes.size()) {
			ok = false;
			return;
		}

		v = static_cast<u8>(bytes[position++]);
	}

	void text(CL::String &v, usize max)
	{
		u8 lo { }, hi { };
		byte(lo);
		byte(hi);

		usize const size { usize(lo) + 256 * usize(hi) };
		if (!ok || size > max || size > bytes.size() - position) {
			ok = false;
			return;
		}

		auto result {
			CL::String::make(CL::StringView(bytes.data() + position, size)),
		};
		if (result.is_err()) {
			ok = false;
			return;
		}

		v = CL::move(result.unwrap());
		position += size;
	}
};

inline auto is_valid_name(CL::StringView name) -> bool
{
	if (!name.size() || name.size() > 12)
		return false;

	bool nonblank { false };

	for (usize i { }; i < name.size(); ++i) {
		char c { name.data()[i] };
		if (!((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z')
		        || (c >= '0' && c <= '9') || c == '-' || c == '_'))
			return false;

		nonblank |= c != '-';
	}

	return nonblank;
}

template<typename IO>
auto transfer(IO &io, ProjectData &data, CL::PathView directory,
    InstrumentRegistry const *registry) -> bool
{
	auto name { data.name_without_empty_cells() };
	CL::String title { name.view() };
	io.text(title, 12);
	if (io.reading && io.ok)
		for (usize i { }; i < title.size(); ++i)
			if (title.data()[i] == ' ')
				title.data()[i] = '-';

	CL::StringView title_view { title.data(), title.size() };
	if (!io.ok || !is_valid_name(title_view))
		return false;

	if (io.reading) {
		data.project_name = CL::FixedString<12>(title_view);
		data.project_name = data.name_without_empty_cells();
	}

	auto tempo { data.project_config.get_value("tempo") };
	io.byte(*tempo->value.get<u8>());
	if (!*tempo->value.get<u8>())
		return false;

	u8 transpose { static_cast<u8>(int(data.transpose) + 48) };
	io.byte(transpose);
	if (transpose > 96)
		return false;

	data.transpose = static_cast<i8>(int(transpose) - 48);

	auto effects {
		[&](auto &step) {
		    for (auto &fx : step.effects.iter()) {
			    io.byte(fx.id);
			    io.byte(fx.parameter);
		    }
		},
	};

	for (auto &row : data.song.iter())
		for (auto &id : row.iter())
			io.byte(id.value);

	for (auto &chain : data.chains.iter())
		for (auto &step : chain.iter()) {
			io.byte(step.phrase.value);
			io.byte(step.transpose);
		}

	for (auto &phrase : data.phrases.iter())
		for (auto &step : phrase.iter()) {
			io.byte(step.note);
			io.byte(step.velocity);
			io.byte(step.instrument.value);
			effects(step);
		}

	for (auto &instrument : data.instruments.iter()) {
		u8 type { static_cast<u8>(instrument.type) };
		io.byte(type);
		if (!io.ok || (io.reading && (!registry || type >= registry->size())))
			return false;

		if (io.reading) {
			instrument.type = type;
			instrument.parameters.reset((*registry)[type].parameters);
		}

		auto const n { instrument.name.view() };
		CL::String label { n };
		io.text(label, 12);
		if (io.reading)
			instrument.name = CL::FixedString<12>(
			    CL::StringView(label.data(), label.size()));

		u8 transpose { static_cast<u8>(instrument.transpose) };
		io.byte(transpose);
		if (transpose > 1)
			return false;

		if (io.reading)
			instrument.transpose = transpose != 0;

		io.byte(instrument.table_tick);

		for (auto &rate : instrument.table_fx_rates.iter())
			io.byte(rate);
		for (auto &step : instrument.table.iter()) {
			io.byte(step.transpose);
			u8 set { static_cast<u8>(step.transpose_set) };
			io.byte(set);
			if (set > 1)
				return false;

			if (io.reading)
				step.transpose_set = set != 0;
			io.byte(step.volume);
			effects(step);
		}

		u8 count { static_cast<u8>(instrument.parameters.size()) };
		io.byte(count);
		if (count != instrument.parameters.size()) {
			auto const migrate { (*registry)[type].load_legacy_parameters };
			if (!io.reading || !migrate
			    || !migrate(count, instrument.parameters))
				return false;
		}

		for (usize i { }; i < count; ++i) {
			u8 value { instrument.parameters.get(i) };
			io.byte(value);
			if (io.reading)
				instrument.parameters.set(i, value);
		}

		for (auto &mod : instrument.mods.iter()) {
			io.byte(mod.type);
			io.byte(mod.target);
			io.byte(mod.depth);
			io.byte(mod.attack);
			io.byte(mod.hold);
			io.byte(mod.decay);
			io.byte(mod.sustain);
			io.byte(mod.release);
			io.byte(mod.peak);
			io.byte(mod.oscillator);
			io.byte(mod.trigger);
			io.byte(mod.frequency);
			io.byte(mod.source);
			io.byte(mod.low);
			io.byte(mod.high);

			if (!io.ok || mod.type >= static_cast<u8>(ModType::Count)
			    || mod.target >= instrument_parameter_modulation_limit
			    || mod.oscillator >= 20 || mod.trigger >= 4
			    || (mod.type == 5 && mod.source > 135)
			    || (mod.type == 6 && mod.source > 2))
				return false;
		}

		CL::String sample;
		if (!io.reading && !instrument.sample_path.is_empty()) {
			auto stored {
				CL::fs::relative_path(instrument.sample_path.view(), directory),
			};
			if (stored.is_err())
				return false;

			sample = CL::String(stored->as_string());
		}

		io.text(sample, 4096);
		if (!io.ok)
			return false;

		if (io.reading && !sample.is_empty()) {
			auto absolute {
				CL::fs::absolute(CL::PathView(sample.view()), directory),
			};
			if (absolute.is_err())
				return false;

			instrument.sample_path = absolute.unwrap();
			if (!(*registry)[instrument.type].load_sample(
			        instrument.sample_path.view(), instrument.sample))
				return false;
		}
	}

	for (auto &channel : data.mixer.iter()) {
		io.byte(channel.volume);
		io.byte(channel.pan);
		io.byte(channel.chorus);
		io.byte(channel.delay);
		io.byte(channel.reverb);
		u8 mute { static_cast<u8>(channel.mute) },
		    solo { static_cast<u8>(channel.solo) };
		io.byte(mute);
		io.byte(solo);
		if (mute > 1 || solo > 1)
			return false;

		channel.mute = mute != 0;
		channel.solo = solo != 0;
	}

	io.byte(data.master_volume);

	for (auto &channel : data.mixer.iter())
		io.byte(channel.dj_filter);
	if (!io.reading || io.version >= 2)
		io.byte(data.master_dj_filter);

	if (!io.reading || io.version >= 3) {
		io.byte(data.scale_lock);
		io.byte(data.scale_root);
		io.byte(data.scale_type);

		if (data.scale_lock > 1 || data.scale_root > 11
		    || data.scale_type >= ProjectData::scale_count)
			return false;

		if (io.reading && io.version == 3) {
			auto &g { data.grooves[0] };
			io.byte(g.length);
			if (g.length < 1 || g.length > 8)
				return false;

			for (int i { }; i < 8; ++i) {
				io.byte(g.ticks[i]);
				if (g.ticks[i] < 1 || g.ticks[i] > 24)
					return false;
			}
		} else {
			for (auto &g : data.grooves.iter()) {
				io.byte(g.length);
				if (g.length < 1 || g.length > ProjectData::groove_steps)
					return false;

				for (auto &ticks : g.ticks.iter()) {
					io.byte(ticks);
					if (ticks < 1 || ticks > 24)
						return false;
				}
			}
		}
	}
	return io.ok;
}

inline auto target_path(ProjectData const &data, CL::Path const &directory)
    -> CL::Path
{
	auto name { data.name_without_empty_cells() };
	auto filename { CL::format("{}.prj", name.view()) };
	CL::Path target { directory };
	target.push(CL::PathView(filename.view()));
	return target;
}

enum class SaveResult { Saved, Exists, Failed };

inline SaveResult save(
    ProjectData &data, CL::Path const &directory, bool overwrite)
{
	if (!is_valid_name(data.project_name.view()))
		return SaveResult::Failed;

	auto target { target_path(data, directory) };
	auto exists { CL::fs::exists(target.view()) };
	if (exists.is_err())
		return SaveResult::Failed;

	if (exists.unwrap() && !overwrite)
		return SaveResult::Exists;

	CL::ArrayList<char> bytes;

	for (usize i { }; i < sizeof(magic); ++i)
		bytes.push(magic[i]);
	bytes.push(static_cast<char>(current_version));

	Writer writer { bytes };
	if (!transfer(writer, data, directory.view(), nullptr))
		return SaveResult::Failed;

	CL::Path temporary { target };
	if (!temporary.add_extension("tmp"))
		return SaveResult::Failed;

	auto file {
		CL::fs::OpenOptions { }.write().create_new().open(temporary.view()),
	};
	if (file.is_err())
		return SaveResult::Failed;

	bool const written {
		file->write_all(CL::Span<char const>(bytes.data(), bytes.size()))
		    .is_ok(),
	};
	bool const flushed { written && file->flush().is_ok() };
	bool const closed { file->close().is_ok() };

	auto result { SaveResult::Failed };
	if (written && flushed && closed) {
		if (overwrite) {
			if (CL::fs::rename(temporary.view(), target.view()).is_ok())
				return SaveResult::Saved;
		} else {
			auto renamed {
				CL::fs::rename_no_replace(temporary.view(), target.view()),
			};
			if (renamed.is_ok()) {
				if (*renamed)
					return SaveResult::Saved;

				result = SaveResult::Exists;
			}
		}
	}

	(void)CL::fs::remove(temporary.view());
	return result;
}

inline auto load(ProjectData &data, InstrumentRegistry const &registry,
    CL::Span<char const> bytes, CL::PathView directory) -> bool
{
	constexpr usize header_size { sizeof(magic) + 1 };
	if (bytes.size() < header_size)
		return false;

	for (usize i { }; i < sizeof(magic); ++i)
		if (bytes[i] != magic[i])
			return false;

	u8 const version { static_cast<u8>(bytes[sizeof(magic)]) };
	if (version < 1 || version > current_version)
		return false;

	CL::Box<ProjectData> candidate { registry };
	Reader reader {
		CL::Span<char const>(
		    bytes.data() + header_size, bytes.size() - header_size),
		0,
		version,
	};
	if (!transfer(reader, *candidate, directory, &registry)
	    || reader.position != reader.bytes.size())
		return false;

	// Invalidate cached sample voices before replacing the project.
	for (usize i { }; i < data.instruments.size(); ++i)
		candidate->instruments[i].sample.generation
		    = data.instruments[i].sample.generation + 1;

	data = CL::move(*candidate);
	return true;
}

inline auto load(ProjectData &data, InstrumentRegistry const &registry,
    CL::Path const &path) -> bool
{
	// Limit allocations from malformed project files.
	auto file { CL::fs::File::open(path.view()) };
	if (file.is_err())
		return false;

	auto size { file->seek(0, CL::fs::SeekFrom::End) };
	if (size.is_err() || size.unwrap() > 4 * 1024 * 1024)
		return false;

	if (file->seek(0, CL::fs::SeekFrom::Start).is_err())
		return false;

	CL::ArrayList<char> bytes;
	char buffer[4096] { };

	for (;;) {
		auto read { file->read(CL::Span<char>(buffer, sizeof(buffer))) };
		if (read.is_err())
			return false;

		if (read.unwrap() == 0)
			break;

		if (bytes.size() + read.unwrap() > 4 * 1024 * 1024)
			return false;

		for (usize i { }; i < read.unwrap(); ++i)
			bytes.push(buffer[i]);
	}

	return load(data, registry,
	    CL::Span<char const>(bytes.data(), bytes.size()), path.parent_path());
}

} // namespace ProjectIO
} // namespace HexKit

export module HexKit:Config;

import CommonLib;

export namespace HexKit {

namespace InterfaceConfig {

inline constexpr char background[] { "core/interface/background" };
inline constexpr char foreground[] { "core/interface/foreground" };
inline constexpr char muted_foreground[] { "core/interface/muted_foreground" };
inline constexpr char primary_accent[] { "core/interface/primary_accent" };
inline constexpr char secondary_accent[] { "core/interface/secondary_accent" };
inline constexpr char play_indicator[] { "core/interface/play_indicator" };
inline constexpr char cursor_animations[] {
	"core/interface/50_cursor_animations"
};
inline constexpr char page_animations[] {
	"core/interface/50_page_animations",
};
inline constexpr char interaction_volume[] {
	"core/interface/51_interaction_volume",
};

}

struct ConfigValue {
	CL::Variant<u8, CL::Color<>, bool> value;
	CL::Variant<u8, CL::Color<>, bool> default_value;
	u32 min { 0 }, max { 255 };
};

inline constexpr char settings_magic[] { 'H', 'K', 'S' };
inline constexpr u8 settings_version { 1 };

struct ConfigStore {
	bool changed { false };

	void load(CL::Path const &directory)
	{
		if (directory.is_empty())
			return;

		auto path { directory };
		path.push("settings.bin");
		auto file { CL::fs::File::open(path.view()) };
		if (file.is_err())
			return;

		char buffer[4096] { };
		usize size { };
		while (size < sizeof(buffer)) {
			auto read {
				file->read(
				    CL::Span<char>(buffer + size, sizeof(buffer) - size)),
			};
			if (read.is_err())
				return;
			if (read.unwrap() == 0)
				break;

			size += read.unwrap();
		}

		if (size < 4 || size == sizeof(buffer))
			return;

		for (usize i { }; i < sizeof(settings_magic); ++i)
			if (buffer[i] != settings_magic[i])
				return;

		if (static_cast<u8>(buffer[3]) != settings_version)
			return;

		for (int pass { }; pass < 2; ++pass) {
			usize pos { 4 };
			while (pos < size) {
				auto const length { static_cast<u8>(buffer[pos++]) };
				if (!length || pos + length + 5 > size)
					return;

				CL::String key { CL::StringView(buffer + pos, length) };
				pos += length;

				auto const type { static_cast<u8>(buffer[pos++]) };
				u32 raw { };
				for (int i { 0 }; i < 4; ++i)
					raw |= static_cast<u32>(static_cast<u8>(buffer[pos++]))
					    << (i * 8);

				if (key == "core/interface/interaction_volume")
					key = InterfaceConfig::interaction_volume;
				auto entry { m_store.get(key) };
				if (!entry)
					continue;

				if (type == 1 && entry->value.get<u8>()) {
					if (raw < entry->min || raw > entry->max)
						return;
					if (pass == 1)
						*entry->value.get<u8>() = static_cast<u8>(raw);
				} else if (type == 2 && entry->value.get<CL::Color<>>()
				    && pass == 1) {
					*entry->value.get<CL::Color<>>() = CL::Color<>(raw);
				} else if (type == 3 && entry->value.get<bool>()) {
					if (raw > 1)
						return;
					if (pass == 1)
						*entry->value.get<bool>() = raw != 0;
				}
			}
		}
	}

	void save(CL::Path const &directory)
	{
		if (directory.is_empty())
			return;

		CL::ArrayList<char> bytes;
		for (auto const c : settings_magic)
			bytes.push(c);

		bytes.push(static_cast<char>(settings_version));
		for (auto const &[key, label] : m_labels.iter()) {
			(void)label;
			auto entry { m_store.get(key) };
			if (!entry || key.size() == 0 || key.size() > 255)
				continue;
			u8 type { };
			u32 raw { };

			if (auto value { entry->value.get<u8>() }; value) {
				type = 1;
				raw = *value;
			} else if (auto value { entry->value.get<CL::Color<>>() }; value) {
				type = 2;
				raw = value->representation().value;
			} else if (auto value { entry->value.get<bool>() }; value) {
				type = 3;
				raw = *value;
			} else {
				continue;
			}

			bytes.push(static_cast<char>(key.size()));
			for (usize i { 0 }; i < key.size(); ++i)
				bytes.push(key.data()[i]);

			bytes.push(static_cast<char>(type));
			for (int i { 0 }; i < 4; ++i)
				bytes.push(static_cast<char>((raw >> (i * 8)) & 0xff));
		}

		auto target { directory };
		target.push("settings.bin");

		auto temporary { directory };
		temporary.push("settings.tmp");

		auto file { CL::fs::File::create(temporary.view()) };
		if (file.is_err())
			return;

		bool const written {
			file->write_all(CL::Span<char const>(bytes.data(), bytes.size()))
			    .is_ok(),
		};
		bool const flushed { written && file->flush().is_ok() };
		bool const closed { file->close().is_ok() };
		if (written && flushed && closed
		    && CL::fs::rename(temporary.view(), target.view()).is_ok())
			changed = false;
	}

	void register_bool(
	    CL::String const k, CL::String const label, bool def = false)
	{
		m_store.insert_or_replace(
		    k, ConfigValue { .value = def, .default_value = def });
		m_labels.insert_or_replace(k, label);
	}

	auto get_value(CL::String const &key) -> CL::Option<ConfigValue &>
	{
		return m_store.get(key);
	}

	void register_color(CL::String const k, CL::String const label,
	    CL::Color<> const def = CL::Color<>::white())
	{
		m_store.insert_or_replace(
		    CL::String(CL::StringView(k.data(), k.size())),
		    ConfigValue {
		        .value = def,
		        .default_value = def,
		        .min = 0,
		        .max = 0xffffff,
		    });
		m_labels.insert_or_replace(k, label);
	}

	void register_byte(CL::String const k, CL::String const label,
	    u8 const def = 0, u8 const min = 0, u8 const max = 255)
	{
		m_store.insert_or_replace(
		    CL::String(CL::StringView(k.data(), k.size())),
		    ConfigValue {
		        .value = def,
		        .default_value = def,
		        .min = min,
		        .max = max,
		    });
		m_labels.insert_or_replace(k, label);
	}

	void register_label(CL::String const k, CL::String const label)
	{
		m_labels.insert_or_replace(k, label);
	}

	CL::Option<u8> get_byte(CL::String const k) const
	{
		auto value {
			m_store.get(CL::String(CL::StringView(k.data(), k.size()))),
		};
		if (!value)
			return { };
		return *value->value.get<u8>();
	}

	CL::Option<CL::Color<>> get_color(CL::String const &k) const
	{
		auto value { m_store.get(k) };
		if (!value)
			return { };
		return *value->value.get<CL::Color<>>();
	}

	CL::Option<bool> get_bool(CL::String const &k) const
	{
		auto value { m_store.get(k) };
		if (!value)
			return { };
		return *value->value.get<bool>();
	}

	CL::Option<CL::Pair<u32, u32>> get_min_max(CL::String const k) const
	{
		auto value {
			m_store.get(CL::String(CL::StringView(k.data(), k.size()))),
		};
		if (!value)
			return { };

		return CL::Pair<u32, u32> { value->min, value->max };
	}

	CL::String const &get_label(CL::String const k) const
	{
		return m_labels.get(k).unwrap_or("");
	}

	CL::TreeMap<CL::String, CL::String> const &get_labels() const
	{
		return m_labels;
	}

	void dump()
	{
		for (auto const &[k, v] : m_labels.iter()) {
			CL::println("{} – {}", k, v);
		}
	}

private:
	CL::HashMap<CL::String, ConfigValue> m_store;
	CL::TreeMap<CL::String, CL::String> m_labels;
};

} // namespace HexKit

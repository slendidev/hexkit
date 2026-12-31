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

}

struct ConfigValue {
	CL::Variant<u8, CL::Color<>, bool> value;
	CL::Variant<u8, CL::Color<>, bool> default_value;
	u32 min { 0 }, max { 255 };
};

struct ConfigStore {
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

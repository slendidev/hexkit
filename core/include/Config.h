#pragma once

#include <map>
#include <string>

import CommonLib;

struct RGB {
	u8 r, g, b;

	u32 as_rgba() { return u32(r) << 24 | u32(g) << 16 | u32(b) << 8 | 0xff; }

	static const RGB White;
};

inline constexpr RGB RGB::White { 0xff, 0xff, 0xff };

struct ConfigValue {
	CL::Variant<u8, RGB> value;
	u32 min { 0 }, max { 255 };
};

struct ConfigStore {
	void register_color(std::string const k, std::string const label,
	    RGB const def = RGB::White)
	{
		m_store.insert_or_replace(
		    CL::String(CL::StringView(k.data(), k.size())),
		    ConfigValue {
		        .value = def,
		        .min = 0,
		        .max = 0xffffff,
		    });
		m_labels[k] = label;
	}

	void register_byte(std::string const k, std::string const label,
	    u8 const def = 0, u8 const min = 0, u8 const max = 255)
	{
		m_store.insert_or_replace(
		    CL::String(CL::StringView(k.data(), k.size())),
		    ConfigValue {
		        .value = def,
		        .min = min,
		        .max = max,
		    });
		m_labels[k] = label;
	}

	void register_label(std::string const k, std::string const label)
	{
		m_labels[k] = label;
	}

	CL::Option<u8> get_byte(std::string const k) const
	{
		auto value
		    = m_store.get(CL::String(CL::StringView(k.data(), k.size())));
		if (!value)
			return { };
		return *value->value.get<u8>();
	}

	CL::Option<RGB> get_color(std::string const k) const
	{
		auto value
		    = m_store.get(CL::String(CL::StringView(k.data(), k.size())));
		if (!value)
			return { };
		return *value->value.get<RGB>();
	}

	CL::Option<CL::Pair<u32, u32>> get_min_max(std::string const k) const
	{
		auto value
		    = m_store.get(CL::String(CL::StringView(k.data(), k.size())));
		if (!value)
			return { };
		return CL::Pair<u32, u32> { value->min, value->max };
	}

	CL::String get_label(CL::String const k) const
	{
		if (!m_labels.contains(k))
			return k;
		return m_labels.at(k);
	}

	std::map<std::string, std::string> const &get_labels() const
	{
		return m_labels;
	}

private:
	CL::HashMap<CL::String, ConfigValue> m_store;
	CL::TreeMap<CL::String, CL::String> m_labels;
};

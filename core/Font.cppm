export module HexKit:Font;

import CommonLib;

export namespace HexKit {

using Glyph = CL::Array<u8, 8>;

/// @brief Data structure containing glyphs for 8x8 fonts.
struct Font {
	/// @brief Load font from UNSCII HEX data.
	Font(CL::StringView const data)
	{
		for (auto const &line : data.lines()) {
			auto const _chunk_res { line.split(':').next_chunk<2>() };
			if (_chunk_res.is_err())
				continue;

			auto const [cp_hex, data_hex] { *_chunk_res };

			auto const _cp_res { CL::from_chars<u32>(cp_hex, 16) };
			if (_cp_res.is_err())
				continue;

			auto const cp { *_cp_res };
			if (cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF))
				continue;

			if (data_hex.size() != 16)
				continue;

			Glyph glyph { };
			uint i { 0 };
			bool valid { true };

			for (auto &chunk : data_hex.as_bytes().chunks_exact(2)) {
				auto const byte {
					CL::from_chars<u8>(static_cast<CL::StringView>(chunk), 16),
				};

				if (byte.is_err()) {
					valid = false;
					break;
				}

				glyph[i++] = *byte;
			}

			if (valid)
				m_glyphs.insert_or_replace(static_cast<u32>(cp), glyph);
		}
	}

	/// @brief Load font from a HEX file.
	Font(CL::PathView const path)
	    : Font { CL::fs::read_to_string(path).unwrap().view() }
	{
	}

	~Font() = default;

	/// @brief Get glyph for a Unicode codepoint.
	auto get(u32 const ch) const -> Glyph const &
	{
		auto const glyph { m_glyphs.get(ch) };
		if (glyph.is_some())
			return *glyph;

		auto const fallback { m_glyphs.get(U'?') };
		if (fallback.is_some())
			return *fallback;

		return EMPTY_GLYPH;
	}

private:
	static constexpr Glyph EMPTY_GLYPH { };

	CL::HashMap<u32, Glyph> m_glyphs;
};

} // namespace HexKit

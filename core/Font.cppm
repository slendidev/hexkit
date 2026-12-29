export module HexKit:Font;

import CommonLib;

export namespace HexKit {

using Glyph = CL::Array<u8, 8>;

/// @brief Data structure containing glyphs for 8x8 fonts.
struct Font {
	/// @brief Load font from memory.
	/// @param data Raw GNU Unifont data.
	Font(CL::StringView const data)
	{
		for (auto const &line : data.lines()) {
			auto const _chunk_res { line.split(':').next_chunk<2>() };
			if (_chunk_res.is_err())
				continue;

			auto const [cp_hex, data_hex] { *_chunk_res };
			auto const _cp_res { CL::from_chars<char>(cp_hex, 16) };
			if (_cp_res.is_err())
				continue;
			auto const cp { *_cp_res };

			auto const _glyph {
				data_hex.as_bytes()
				    .chunks_exact(2)
				    .map([](auto &chunk) {
				        return static_cast<CL::StringView>(chunk);
				    })
				    .map([](auto &e) {
				        return CL::from_chars<u8>(e, 16).unwrap_or(0);
				    })
				    .collect<CL::Array, 8>(),
			};
			if (_glyph.is_err())
				continue;
			auto const glyph { *_glyph };

			m_glyphs.insert_or_replace(cp, glyph);
		}
	}

	/// @brief Load font from a file.
	/// @param path Path to GNU Unifont HEX file to load.
	Font(CL::PathView const path)
	    : Font { CL::fs::read_to_string(path).unwrap().view() }
	{
	}

	~Font() = default;

	/// @brief Get glyph for a character.
	/// @param ch Character to get glyph for.
	auto get(char const ch) const -> Glyph const &
	{
		return m_glyphs.get(ch).unwrap_or(m_glyphs.get('?').unwrap());
	}

private:
	CL::HashMap<char, Glyph> m_glyphs;
};

} // namespace HexKit

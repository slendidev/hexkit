export module HexKit:Font;

import CommonLib;

export namespace HexKit {

using Glyph = CL::Array<u8, 8>;

/// @brief Data structure containing glyphs for 8x8 fonts.
struct Font {
	/// @brief Load font from memory.
	/// @param data Binary data in GNU Unifont HEX format.
	Font(CL::Span<u8> data);

	/// @brief Load font from a file.
	/// @param path Path to GNU Unifont HEX file to load.
	Font(CL::PathView path);

	~Font() = default;

	auto get(char const ch) const -> Glyph const &
	{
		return m_glyphs.get(ch).unwrap_or(m_glyphs.get('?').unwrap());
	}

private:
	CL::HashMap<char, Glyph> m_glyphs;
};

} // namespace HexKit

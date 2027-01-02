export module HexKit:Renderer;

import CommonLib;
import smath;

import :Backend;
import :Font;

export namespace HexKit {

struct Rect {
	smath::Vec2 pos { }, size { };
};

/// @brief Renderer interface. This handles 2D graphics rendering as well as
/// framebuffer swapping.
struct Renderer {
	using Framebuffer = CL::Array<CL::Color<>, SCREEN_W * SCREEN_H>;

	/// @brief Swap the framebuffer and return the display framebuffer.
	[[nodiscard]]
	auto swap(u64 time_ns) noexcept -> Framebuffer &
	{
		m_dt = m_has_swapped && time_ns >= m_last_swap
		    ? static_cast<float>(time_ns - m_last_swap) / 1000000000.f
		    : 0.f;
		m_last_swap = time_ns;
		m_has_swapped = true;

		auto &ret { work_fb() };
		m_current = (m_current + 1) % 2;

		return ret;
	}

	[[nodiscard]]
	auto dt() const noexcept -> float
	{
		return m_dt;
	}

	[[nodiscard]]
	auto fps() const noexcept -> float
	{
		return m_dt > 0.f ? 1.f / m_dt : 0.f;
	}

	auto framebuffer() noexcept -> Framebuffer const & { return work_fb(); }

	void slide_page(Framebuffer const &outgoing, int dx, int dy) noexcept
	{
		constexpr int top { 32 }, bottom { SCREEN_H - 24 };
		auto const incoming { work_fb() };
		auto &destination { work_fb() };
		int const old_dx { dx > 0 ? dx - SCREEN_W : dx + SCREEN_W };
		int const old_dy { dy > 0 ? dy - (bottom - top) : dy + (bottom - top) };

		for (int y { top }; y < bottom; ++y) {
			for (int x { }; x < SCREEN_W; ++x) {
				int const source_x { x - dx }, source_y { y - dy };
				if (source_x >= 0 && source_x < SCREEN_W && source_y >= top
				    && source_y < bottom) {
					destination[y * SCREEN_W + x]
					    = incoming[source_y * SCREEN_W + source_x];
				} else {
					int const old_x { x - (dx ? old_dx : 0) };
					int const old_y { y - (dy ? old_dy : 0) };
					if (old_x >= 0 && old_x < SCREEN_W && old_y >= top
					    && old_y < bottom)
						destination[y * SCREEN_W + x]
						    = outgoing[old_y * SCREEN_W + old_x];
				}
			}
		}
	}

	/// @brief Clear the framebuffer with a color.
	void clear(CL::Color<> const color) noexcept
	{
		auto &fb { work_fb() };

		for (auto &pixel : fb.iter())
			pixel = color;
	}

	/// @brief Draw a single pixel, clipped to the framebuffer.
	void put_pixel(CL::Color<> const color, int const x, int const y) noexcept
	{
		if (x >= 0 && x < static_cast<int>(SCREEN_W) && y >= 0
		    && y < static_cast<int>(SCREEN_H))
			blend_pixel(work_fb()[y * SCREEN_W + x], color);
	}

	void put_pixel(CL::Color<> const color, smath::Vec2 const pos) noexcept
	{
		put_pixel(color, static_cast<int>(pos.x()), static_cast<int>(pos.y()));
	}

	/// @brief Draw a line.
	/// @param color The color of the line.
	/// @param start The starting point of the line.
	/// @param end The ending point of the line.
	void put_line(CL::Color<> const color, smath::Vec2 const start,
	    smath::Vec2 const end) noexcept
	{
		auto &fb { work_fb() };

		int x0 { static_cast<int>(start.x()) };
		int y0 { static_cast<int>(start.y()) };
		int const x1 { static_cast<int>(end.x()) };
		int const y1 { static_cast<int>(end.y()) };

		int const dx { x1 > x0 ? x1 - x0 : x0 - x1 };
		int const dy { y1 > y0 ? y0 - y1 : y1 - y0 };

		int const sx { x0 < x1 ? 1 : -1 };
		int const sy { y0 < y1 ? 1 : -1 };

		int err { dx + dy };

		for (;;) {
			if (x0 >= 0 && x0 < static_cast<int>(SCREEN_W) && y0 >= 0
			    && y0 < static_cast<int>(SCREEN_H))
				blend_pixel(fb[y0 * SCREEN_W + x0], color);

			if (x0 == x1 && y0 == y1)
				break;

			int const e2 { 2 * err };

			if (e2 >= dy) {
				err += dy;
				x0 += sx;
			}

			if (e2 <= dx) {
				err += dx;
				y0 += sy;
			}
		}
	}

	/// @brief Draw a rectangle.
	/// @param color The color of the rectangle.
	/// @param pos The position of the rectangle.
	/// @param size The size of the rectangle.
	void draw_rectangle(CL::Color<> const color, smath::Vec2 const pos,
	    smath::Vec2 const size) noexcept
	{
		auto &fb { work_fb() };

		int const x0 { static_cast<int>(pos.x()) };
		int const y0 { static_cast<int>(pos.y()) };
		int const x1 { static_cast<int>(pos.x() + size.x()) };
		int const y1 { static_cast<int>(pos.y() + size.y()) };

		for (int y { y0 }; y < y1; ++y) {
			for (int x { x0 }; x < x1; ++x) {
				if (x >= 0 && x < static_cast<int>(SCREEN_W) && y >= 0
				    && y < static_cast<int>(SCREEN_H))
					blend_pixel(fb[y * SCREEN_W + x], color);
			}
		}
	}

	/// @brief Draw a rectangle outline.
	/// @param color The color of the rectangle outline.
	/// @param pos The position of the rectangle outline.
	/// @param size The size of the rectangle outline.
	void draw_rectangle_outline(CL::Color<> const color, smath::Vec2 const pos,
	    smath::Vec2 const size) noexcept
	{
		auto &fb { work_fb() };

		int const x0 { static_cast<int>(pos.x()) };
		int const y0 { static_cast<int>(pos.y()) };
		int const x1 { static_cast<int>(pos.x() + size.x()) };
		int const y1 { static_cast<int>(pos.y() + size.y()) };

		for (int y { y0 }; y < y1; ++y) {
			for (int x { x0 }; x < x1; ++x) {
				if (x == x0 || x == x1 - 1 || y == y0 || y == y1 - 1) {
					if (x >= 0 && x < static_cast<int>(SCREEN_W) && y >= 0
					    && y < static_cast<int>(SCREEN_H))
						blend_pixel(fb[y * SCREEN_W + x], color);
				}
			}
		}
	}

	/// @brief Draw a glyph.
	/// @param color The color of the glyph.
	/// @param font The font to use for the glyph.
	/// @param ch The character to draw.
	/// @param pos The position of the glyph.
	void draw_glyph(CL::Color<> const color, Font const &font, u32 const ch,
	    smath::Vec2 const pos) noexcept
	{
		auto &fb { work_fb() };
		auto const &glyph { font.get(ch) };

		int const x0 { static_cast<int>(pos.x()) };
		int const y0 { static_cast<int>(pos.y()) };

		for (int y { 0 }; y < 8; ++y) {
			for (int x { 0 }; x < 8; ++x) {
				if (!(glyph[y] & (0x80 >> x)))
					continue;

				int const px { x0 + x };
				int const py { y0 + y };

				if (px >= 0 && px < static_cast<int>(SCREEN_W) && py >= 0
				    && py < static_cast<int>(SCREEN_H))
					blend_pixel(fb[py * SCREEN_W + px], color);
			}
		}
	}

	/// @brief Draw a string.
	/// @param color The color of the text.
	/// @param font The font to use for the text.
	/// @param str The string to draw.
	void draw_string(CL::Color<> const color, Font const &font,
	    CL::StringView const str, smath::Vec2 const pos) noexcept
	{
		auto cursor { pos };

		for (auto const &ch : str.iter()) {
			if (*ch == U'\n') {
				cursor.x() = pos.x();
				cursor.y() += 8;
				continue;
			}

			draw_glyph(color, font, *ch, cursor);
			cursor.x() += 8;
		}
	}

	/// @brief Draw word-wrapped text and return its height in pixels.
	/// Explicit newlines are preserved; overlong words are split at glyph
	/// boundaries. Horizontal whitespace between words is collapsed to a single
	/// space.
	auto draw_wrapped_string(CL::Color<> const color, Font const &font,
	    CL::StringView const str, smath::Vec2 const pos, int max_width) noexcept
	    -> float
	{
		int const columns { CL::Math::min(max_width, SCREEN_W) / 8 };
		if (columns <= 0 || str.is_empty())
			return 0.f;

		u32 word[SCREEN_W / 8] { };
		int length { }, column { };
		float y { pos.y() };
		bool space { };

		auto newline = [&] {
			column = 0;
			y += 8;
			space = false;
		};

		auto flush = [&] {
			if (!length)
				return;

			int const gap { space && column > 0 ? 1 : 0 };

			if (column + gap + length > columns)
				newline();
			else
				column += gap;

			for (int i { }; i < length; ++i) {
				draw_glyph(color, font, word[i], { pos.x() + column * 8.f, y });
				++column;
			}
			length = 0;
			space = false;
		};

		for (auto const &ch : str.iter()) {
			if (*ch == U'\n') {
				flush();
				newline();
			} else if (*ch == U' ' || *ch == U'\t') {
				flush();
				space = true;
			} else {
				if (length == columns)
					flush();
				word[length++] = *ch;
			}
		}

		flush();
		return y - pos.y() + 8.f;
	}

	/// @brief Measure the size of a string.
	/// @param str The string to measure.
	[[nodiscard]]
	auto measure_string(CL::StringView const str) const noexcept -> smath::Vec2
	{
		uint width { 0 };
		uint height { 8 };
		uint line_width { 0 };

		for (auto const &ch : str.iter()) {
			if (ch == U'\n') {
				line_width = 0;
				height += 8;
				continue;
			}

			line_width += 8;
			if (line_width > width)
				width = line_width;
		}

		return smath::Vec2 {
			static_cast<float>(width),
			static_cast<float>(height),
		};
	}

	constexpr auto width() const -> int { return SCREEN_W; }
	constexpr auto height() const -> int { return SCREEN_W; }

private:
	// Composite straight-alpha colors into the opaque display framebuffer.
	static void blend_pixel(CL::Color<> &dst, CL::Color<> const src) noexcept
	{
		auto const rgba { src.as_rgba8() };
		unsigned const alpha { rgba[3] };
		if (alpha == 0xff) {
			dst = src;
			return;
		}

		if (alpha == 0)
			return;

		auto const bg { dst.as_rgba8() };
		auto const blend {
			[&](int channel) -> u8 {
			    return static_cast<u8>(
			        (rgba[channel] * alpha + bg[channel] * (255 - alpha) + 127)
			        / 255);
			},
		};

		dst = CL::Color<>(blend(0), blend(1), blend(2), u8 { 0xff });
	}

	auto work_fb() noexcept -> Framebuffer & { return m_fbs[m_current]; }

	u64 m_last_swap { };
	bool m_has_swapped { };
	float m_dt { 0.f };

	uint m_current { 0 };
	CL::Array<Framebuffer, 2> m_fbs { };
};
}

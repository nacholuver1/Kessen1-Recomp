// SPDX-License-Identifier: GPL-3.0+
#include "kz_button_icons.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <atomic>
#include <cmath>
#include <cstring>
#include <mutex>
#include <vector>

// All coordinates are texels of the original 512x256 sheet (Kessen I's HUD sheet; the icon rectangles were read from the
// sheet's palette dumps, see docs/k1-textures.md and work/review/icons-result.md). Shapes are tests of a point; each output pixel is sampled
// 4x4 times. Alpha is kept as the palette has it (0, 1 or 128: the game alpha-tests some of these draws), so the outer
// edge of a shape is hard at the output resolution and only the colour edges inside it are smoothed.
namespace
{
	constexpr int W = kKzIconSheetWidth, H = kKzIconSheetHeight, S = kKzIconScale, SS = 4;

	struct Color
	{
		int r = 0, g = 0, b = 0, a = 0;
		bool visible() const { return a > 0; }
	};

	Color unpack(uint32_t p) { return {int(p & 255), int((p >> 8) & 255), int((p >> 16) & 255), int(p >> 24)}; }
	uint32_t pack(const Color& c) { return uint32_t(c.r) | (uint32_t(c.g) << 8) | (uint32_t(c.b) << 16) | (uint32_t(c.a) << 24); }

	Color shade(Color c, float f)
	{
		c.r = std::clamp(int(c.r * f), 0, 255);
		c.g = std::clamp(int(c.g * f), 0, 255);
		c.b = std::clamp(int(c.b * f), 0, 255);
		return c;
	}

	// ---- shapes ----

	bool inEllipse(float x, float y, float cx, float cy, float rx, float ry)
	{
		const float dx = (x - cx) / rx, dy = (y - cy) / ry;
		return dx * dx + dy * dy <= 1.0f;
	}

	bool inRound(float x, float y, float x0, float y0, float x1, float y1, float r)
	{
		if (x < x0 || x > x1 || y < y0 || y > y1)
			return false;
		const float dx = std::max({x0 + r - x, 0.0f, x - (x1 - r)});
		const float dy = std::max({y0 + r - y, 0.0f, y - (y1 - r)});
		return dx * dx + dy * dy <= r * r;
	}

	// Convex polygon, points in either order.
	template <int N>
	bool inPoly(float x, float y, const float (&p)[N][2], float grow = 0.0f)
	{
		float area = 0.0f;
		for (int i = 0; i < N; ++i)
			area += p[i][0] * p[(i + 1) % N][1] - p[(i + 1) % N][0] * p[i][1];
		const float sign = area > 0 ? 1.0f : -1.0f;
		for (int i = 0; i < N; ++i)
		{
			const float ex = p[(i + 1) % N][0] - p[i][0], ey = p[(i + 1) % N][1] - p[i][1];
			const float d = sign * (ex * (y - p[i][1]) - ey * (x - p[i][0])) / std::sqrt(ex * ex + ey * ey);
			if (d < -grow)
				return false;
		}
		return true;
	}

	float segDist(float x, float y, float ax, float ay, float bx, float by)
	{
		const float ex = bx - ax, ey = by - ay, len = ex * ex + ey * ey;
		const float t = len > 0 ? std::clamp(((x - ax) * ex + (y - ay) * ey) / len, 0.0f, 1.0f) : 0.0f;
		const float dx = x - (ax + t * ex), dy = y - (ay + t * ey);
		return std::sqrt(dx * dx + dy * dy);
	}

	// ---- lettering: polylines in a unit box; -1 breaks the line ----

	const float* glyph(char c, int& n)
	{
#define KZ_GLYPH(ch, ...)                          \
	case ch:                                       \
	{                                              \
		static const float p[] = {__VA_ARGS__};    \
		n = int(sizeof(p) / sizeof(p[0])) / 2;     \
		return p;                                  \
	}
		switch (c)
		{
			KZ_GLYPH('A', 0, 1, .5f, 0, 1, 1, -1, -1, .2f, .65f, .8f, .65f)
			KZ_GLYPH('B', 0, 0, 0, 1, .7f, 1, 1, .85f, 1, .65f, .7f, .5f, 0, .5f, -1, -1, 0, 0, .65f, 0, .9f, .13f, .9f, .37f, .7f, .5f)
			KZ_GLYPH('C', 1, .15f, .75f, 0, .25f, 0, 0, .2f, 0, .8f, .25f, 1, .75f, 1, 1, .85f)
			KZ_GLYPH('E', 1, 0, 0, 0, 0, 1, 1, 1, -1, -1, 0, .5f, .8f, .5f)
			KZ_GLYPH('I', .5f, 0, .5f, 1)
			KZ_GLYPH('K', 0, 0, 0, 1, -1, -1, 1, 0, 0, .6f, -1, -1, .3f, .4f, 1, 1)
			KZ_GLYPH('L', 0, 0, 0, 1, 1, 1)
			KZ_GLYPH('M', 0, 1, 0, 0, .5f, .55f, 1, 0, 1, 1)
			KZ_GLYPH('N', 0, 1, 0, 0, 1, 1, 1, 0)
			KZ_GLYPH('R', 0, 1, 0, 0, .7f, 0, 1, .15f, 1, .38f, .7f, .53f, 0, .53f, -1, -1, .55f, .53f, 1, 1)
			KZ_GLYPH('S', 1, .12f, .75f, 0, .25f, 0, 0, .14f, 0, .36f, .25f, .5f, .75f, .5f, 1, .64f, 1, .86f, .75f, 1, .25f, 1, 0, .88f)
			KZ_GLYPH('T', 0, 0, 1, 0, -1, -1, .5f, 0, .5f, 1)
			KZ_GLYPH('U', 0, 0, 0, .8f, .25f, 1, .75f, 1, 1, .8f, 1, 0)
			KZ_GLYPH('V', 0, 0, .5f, 1, 1, 0)
			KZ_GLYPH('W', 0, 0, .25f, 1, .5f, .4f, .75f, 1, 1, 0)
			KZ_GLYPH('X', 0, 0, 1, 1, -1, -1, 1, 0, 0, 1)
			KZ_GLYPH('Y', 0, 0, .5f, .5f, 1, 0, -1, -1, .5f, .5f, .5f, 1)
			KZ_GLYPH('1', .15f, .22f, .6f, 0, .6f, 1)
			KZ_GLYPH('2', 0, .2f, .25f, 0, .75f, 0, 1, .2f, 1, .38f, 0, 1, 1, 1)
			KZ_GLYPH('3', 0, .1f, .25f, 0, .75f, 0, 1, .16f, 1, .34f, .75f, .49f, .35f, .5f, -1, -1, .75f, .49f, 1, .66f, 1, .84f, .75f, 1, .25f, 1, 0, .9f)
		default:
			n = 0;
			return nullptr;
		}
#undef KZ_GLYPH
	}

	// A line of text filling the box x0..x1, y0..y1 with strokes `weight` thick.
	bool inText(float x, float y, const char* text, float x0, float y0, float x1, float y1, float weight)
	{
		const float h = weight * 0.5f;
		if (x < x0 || x > x1 || y < y0 || y > y1)
			return false;
		const int len = int(std::strlen(text));
		const float gap = len > 1 ? weight * 0.7f : 0.0f;
		const float gw = (x1 - x0 - gap * float(len - 1)) / float(len);
		for (int i = 0; i < len; ++i)
		{
			int n = 0;
			const float* p = glyph(text[i], n);
			const float ox = x0 + float(i) * (gw + gap) + h, oy = y0 + h;
			const float sx = std::max(gw - weight, 0.0f), sy = y1 - y0 - weight;
			for (int k = 0; k + 1 < n; ++k)
			{
				if (p[2 * k] < 0 || p[2 * k + 2] < 0)
					continue;
				if (segDist(x, y, ox + p[2 * k] * sx, oy + p[2 * k + 1] * sy, ox + p[2 * k + 2] * sx, oy + p[2 * k + 3] * sy) <= h)
					return true;
			}
		}
		return false;
	}

	// ---- drawing ----

	// What a point of an icon is painted with: one of the colours its caller read from the sheet, lightened or darkened.
	// The shapes never depend on the colours, so they are worked out once per style (recorded below) and each palette
	// only fills them in: building a sheet took about 240 ms when every sample was tested again, on the GS thread, for
	// every colour set a banner uses.
	struct Ink
	{
		int role = -1;     // index into the icon's colours, -1: nothing
		float shade = 1.0f;
		bool lend = false; // invisible, only lends its colour to the filtered edge
	};

	struct Run // the samples of one output pixel that share a colour and (nearly) a shade
	{
		uint8_t role, lend, count;
		float shadeSum;
	};
	struct Pixel
	{
		uint32_t offset;
		uint16_t first, runs;
	};
	struct Rect // one replace() call
	{
		std::vector<Pixel> pixels;
		std::vector<Run> runs;
		std::vector<uint32_t> start; // per pixel: its first run
	};
	using Layout = std::vector<Rect>;

	struct Sheet
	{
		const uint32_t* src;
		int pitch;
		uint32_t* dst;
		Layout* record;       // set: only record the shapes
		const Layout* layout; // else: colour these
		mutable size_t next = 0;

		Color texel(int x, int y) const { return unpack(src[y * pitch + x]); }

		// The most frequent visible colour of a rectangle (labels are one flat colour).
		Color common(int x0, int y0, int x1, int y1) const
		{
			uint32_t seen[64];
			int count[64], n = 0;
			for (int y = y0; y < y1; ++y)
				for (int x = x0; x < x1; ++x)
				{
					const uint32_t p = src[y * pitch + x];
					if (!(p >> 24))
						continue;
					int i = 0;
					while (i < n && seen[i] != p)
						++i;
					if (i == n && n < 64)
						seen[n] = p, count[n++] = 0;
					if (i < n)
						++count[i];
				}
			int best = -1;
			for (int i = 0; i < n; ++i)
				if (best < 0 || count[i] > count[best])
					best = i;
			return best < 0 ? Color{} : unpack(seen[best]);
		}

		// Replaces the rectangle with the icon: `paint(x, y)` says what covers a point relative to its top left corner,
		// `colors` are the colours its Inks refer to.
		template <typename F>
		void replace(int x0, int y0, int x1, int y1, std::initializer_list<Color> colors, F paint) const
		{
			if (record)
			{
				Rect rect;
				for (int Y = y0 * S; Y < y1 * S; ++Y)
					for (int X = x0 * S; X < x1 * S; ++X)
					{
						Run runs[SS * SS];
						int n = 0;
						for (int j = 0; j < SS; ++j)
							for (int i = 0; i < SS; ++i)
							{
								const Ink ink = paint((X + (i + 0.5f) / SS) / S - x0, (Y + (j + 0.5f) / SS) / S - y0);
								if (ink.role < 0)
									continue;
								int k = 0;
								while (k < n && !(runs[k].role == ink.role && runs[k].lend == uint8_t(ink.lend) &&
								                  std::fabs(runs[k].shadeSum / runs[k].count - ink.shade) < 0.1f))
									++k;
								if (k == n)
									runs[n++] = {uint8_t(ink.role), uint8_t(ink.lend), 0, 0.0f};
								++runs[k].count;
								runs[k].shadeSum += ink.shade;
							}
						rect.pixels.push_back({uint32_t(Y * W * S + X), 0, uint16_t(n)});
						rect.start.push_back(uint32_t(rect.runs.size()));
						rect.runs.insert(rect.runs.end(), runs, runs + n);
					}
				record->push_back(std::move(rect));
				return;
			}

			const Rect& rect = (*layout)[next++];
			const Color* role = colors.begin();
			for (size_t p = 0; p < rect.pixels.size(); ++p)
			{
				int r = 0, g = 0, b = 0, a = 0, covered = 0, any = 0, ar = 0, ag = 0, ab = 0;
				const Run* run = rect.runs.data() + rect.start[p];
				for (const Run* const end = run + rect.pixels[p].runs; run != end; ++run)
				{
					const Color base = role[run->role];
					const Color c = shade(base, run->shadeSum / run->count);
					const int count = run->count;
					if (!run->lend && c.visible())
						r += c.r * count, g += c.g * count, b += c.b * count, a = std::max(a, c.a), covered += count;
					else if (c.r | c.g | c.b)
						ar += c.r * count, ag += c.g * count, ab += c.b * count, any += count;
				}
				Color out;
				if (covered * 2 >= SS * SS)
					out = {r / covered, g / covered, b / covered, a};
				else if (covered)
					out = {r / covered, g / covered, b / covered, 0}; // no dark fringe under bilinear sampling
				else if (any)
					out = {ar / any, ag / any, ab / any, 0};
				dst[rect.pixels[p].offset] = pack(out);
			}
		}
	};

	// The sheet's own pixels, each repeated: draws that take the nearest texel look exactly as before, and filtered
	// ones keep their pixel edges within a quarter texel. One source row is widened once and copied S times (8 MB of
	// output: a per-pixel loop took several ms more).
	void enlarge(const Sheet& s)
	{
		for (int y = 0; y < H; ++y)
		{
			uint32_t* row = s.dst + size_t(y) * S * W * S;
			const uint32_t* in = s.src + size_t(y) * s.pitch;
			for (int x = 0; x < W; ++x)
			{
				const uint32_t p = in[x];
				row[x * S] = row[x * S + 1] = row[x * S + 2] = row[x * S + 3] = p;
			}
			for (int k = 1; k < S; ++k)
				std::memcpy(row + size_t(k) * W * S, row, size_t(W) * S * sizeof(uint32_t));
		}
	}

	// An invisible pixel that still lends its colour to the filtered edge.
	Ink edgeOf(Ink ink)
	{
		ink.lend = true;
		return ink;
	}
	Ink shade(Ink ink, float f)
	{
		ink.shade *= f;
		return ink;
	}

	Color xboxColor(char letter, Color sampled)
	{
		// A grey or tan symbol is the game's dimmed look: keep it. A coloured one takes the Xbox colour.
		if (std::max({sampled.r, sampled.g, sampled.b}) - std::min({sampled.r, sampled.g, sampled.b}) < 45)
			return sampled;
		Color c = letter == 'A' ? Color{110, 200, 80, 0} : letter == 'B' ? Color{230, 80, 70, 0}
		          : letter == 'X' ? Color{80, 150, 240, 0} : Color{245, 200, 50, 0};
		c.a = sampled.a;
		return c;
	}

	enum Face { Circle, Cross, Triangle, Square };

	// A face button, 26 wide and 25 high: a short cylinder with the symbol on its top.
	void faceButton(const Sheet& s, int x0, int y0, int x1, int y1, Face face, int symX, int symY, int style)
	{
		// (symX, symY) is on the symbol's stroke; the strokes alternate two palette entries, so look around it too.
		Color top = s.texel(x0 + 3, y0 + 7), edgeColor = s.texel(x0 + 12, y1 - 1);
		const char letter = face == Circle ? 'B' : face == Cross ? 'A' : face == Triangle ? 'Y' : 'X';
		Color sym = s.texel(symX, symY);
		const auto contrast = [&](const Color& c)
		{ return c.visible() ? std::abs(c.r - top.r) + std::abs(c.g - top.g) + std::abs(c.b - top.b) : -1; };
		for (const int d : {-1, 1})
			for (const Color c : {s.texel(symX + d, symY), s.texel(symX, symY + d)})
				if (contrast(c) > contrast(sym))
					sym = c;
		if (style == kKzIconsXbox)
			sym = xboxColor(letter, sym);
		if (!top.visible())
			edgeColor = {}; // a palette that only draws the symbols
		if (!sym.visible())
			sym = top;
		if (!top.visible())
			top = {};

		const Ink symbol{0}, body{1}, edge{2};
		s.replace(x0, y0, x1, y1, {sym, top, edgeColor}, [&](float x, float y) -> Ink
		{
			const float w = float(x1 - x0);
			const float cx = w * 0.5f;
			y *= 25.0f / float(y1 - y0); // some copies on the sheet are a row shorter
			{
				bool on = false;
				if (style == kKzIconsXbox)
				{
					const char text[2] = {letter, 0};
					on = inText(x, y, text, cx - 5.0f, 3.2f, cx + 5.0f, 15.0f, 2.3f);
				}
				else if (face == Circle)
					on = inEllipse(x, y, cx, 9.0f, 9.0f, 6.0f) && !inEllipse(x, y, cx, 9.0f, 7.2f, 4.3f);
				else if (face == Cross)
					on = segDist(x, y, cx - 7.5f, 4.6f, cx + 7.5f, 13.4f) <= 1.05f || segDist(x, y, cx + 7.5f, 4.6f, cx - 7.5f, 13.4f) <= 1.05f;
				else if (face == Triangle)
					on = segDist(x, y, cx, 3.4f, cx - 8.0f, 12.6f) <= 1.0f || segDist(x, y, cx, 3.4f, cx + 8.0f, 12.6f) <= 1.0f ||
					     segDist(x, y, cx - 8.0f, 12.6f, cx + 8.0f, 12.6f) <= 1.0f;
				else
					on = inRound(x, y, cx - 7.5f, 3.6f, cx + 7.5f, 14.4f, 0.6f) && !inRound(x, y, cx - 5.6f, 5.4f, cx + 5.6f, 12.6f, 0.3f);
				if (on)
					return symbol;
			}
			const bool outer = inEllipse(x, y, cx, 9.5f, cx, 9.5f) || inEllipse(x, y, cx, 15.0f, cx, 10.0f) ||
			                   (x >= 0 && x <= w && y >= 9.5f && y <= 15.0f);
			if (!outer)
				return edgeOf(edge);
			if (inEllipse(x, y, cx, 9.4f, cx - 1.6f, 8.6f))
				return shade(body, 1.07f - 0.14f * (y / 18.0f)); // the lit top
			if (inEllipse(x, y, cx, 10.1f, cx - 1.0f, 8.8f))
				return x < cx ? shade(body, 1.7f) : shade(body, 0.85f); // rim: bright lower left
			const bool inner = inEllipse(x, y, cx, 9.5f, cx - 1.0f, 8.7f) || inEllipse(x, y, cx, 15.0f, cx - 1.0f, 9.0f) ||
			                   (x >= 1.0f && x <= w - 1.0f && y >= 9.5f && y <= 15.0f);
			if (!inner)
				return y > 11.0f ? edge : shade(body, 0.75f);
			const float t = x / w;
			return shade(body, 0.80f - 0.32f * t); // the side, darker to the right
		});
	}

	// L1 R1 L2 R2: 50 x 25, a raised middle on a rounded block. The label is embossed in the original: a light stroke with a
	// dark one on its left; the same two colours are used here.
	void shoulder(const Sheet& s, int x0, int y0, const char* ps, const char* xbox, int style)
	{
		const Color top = s.texel(x0 + 30, y0 + 15);
		const Color edgeColor = top.visible() ? s.texel(x0 + 30, y0 + 24) : Color{};
		// A stroke of the label (L1 R1 L2 R2 all have a stem near x 15..16): the most contrasting of a few places.
		const auto contrast = [&](const Color& c)
		{ return c.visible() ? std::abs(c.r - top.r) + std::abs(c.g - top.g) + std::abs(c.b - top.b) : -1; };
		Color textColor = s.texel(x0 + 16, y0 + 10);
		int tx = x0 + 16, ty = y0 + 10;
		for (const int dy : {-3, -2, -1, 1, 2})
			if (contrast(s.texel(x0 + 16, y0 + 10 + dy)) > contrast(textColor))
				textColor = s.texel(x0 + 16, y0 + 10 + dy), ty = y0 + 10 + dy;
		const Color shadowColor = s.texel(tx - 1, ty);
		const char* label = style == kKzIconsXbox ? xbox : ps;
		// The front and the right end are darker palette entries of their own.
		const Color front = s.texel(x0 + 30, y0 + 21), right = s.texel(x0 + 36, y0 + 10);
		const Ink text{0}, body{1}, edge{2}, shadow{3}, frontInk{4}, rightInk{5};
		s.replace(x0, y0, x0 + 50, y0 + 25,
		          {textColor.visible() ? textColor : top, top, edgeColor, shadowColor.visible() ? shadowColor : top,
		           front.visible() ? front : top, right.visible() ? right : top},
		          [&](float x, float y) -> Ink
		{
			if (inText(x, y, label, 15.0f, 4.0f, 33.5f, 15.5f, 1.9f))
				return text;
			if (inText(x + 0.9f, y + 0.2f, label, 15.0f, 4.0f, 33.5f, 15.5f, 1.9f))
				return shadow;
			// The silhouette: a raised middle on a rounded block.
			if (!(inRound(x, y, 0.0f, 2.0f, 50.0f, 25.0f, 6.0f) || inRound(x, y, 15.0f, 0.0f, 35.0f, 8.0f, 2.0f)))
				return edgeOf(edge);
			if (!(inRound(x, y, 1.0f, 3.0f, 49.0f, 24.0f, 5.2f) || inRound(x, y, 16.0f, 1.0f, 34.0f, 8.0f, 1.5f)))
				return y > 8.0f ? edge : shade(body, 0.8f);
			if (y > 18.5f)
				return frontInk; // the front, darker
			if (x > 43.5f)
				return frontInk; // the right end in shadow
			if (x > 34.0f)
				return rightInk;
			return shade(body, x < 4.0f ? 0.93f : 1.0f);
		});
	}

	// The D-pad, 32 x 31 (x 96, y 80 on the sheet): four arms pointing at the middle, chamfered, each with a darker lower band.
	void dpad(const Sheet& s, int x0, int y0)
	{
		const Color top = s.texel(x0 + 16, y0 + 4), low = s.texel(x0 + 16, y0 + 28);
		const Color edgeColor = top.visible() ? s.texel(x0 + 16, y0 + 30) : Color{};
		const Ink topInk{0}, lowInk{1}, edgeInk{2};
		s.replace(x0, y0, x0 + 32, y0 + 31, {top, low.visible() ? low : top, edgeColor}, [&](float x, float y) -> Ink
		{
			// Fitted to the sheet's outline (IoU 0.99 over the 32 x 31 box): a flat tip, a gap of one texel between neighbours.
			static const float arm[4][8][2] = {
				{{9.5f, 0.0f}, {22.5f, 0.0f}, {23.0f, 0.5f}, {23.0f, 8.0f}, {17.0f, 14.0f}, {15.0f, 14.0f}, {9.0f, 8.0f}, {9.0f, 0.5f}},          // up
				{{32.0f, 8.5f}, {31.5f, 8.0f}, {24.6f, 8.0f}, {19.0f, 13.6f}, {19.0f, 17.4f}, {24.6f, 23.0f}, {31.5f, 23.0f}, {32.0f, 22.5f}},   // right
				{{9.5f, 31.0f}, {22.5f, 31.0f}, {23.0f, 30.5f}, {23.0f, 23.0f}, {17.0f, 17.0f}, {15.0f, 17.0f}, {9.0f, 23.0f}, {9.0f, 30.5f}},   // down
				{{0.0f, 8.5f}, {0.5f, 8.0f}, {7.4f, 8.0f}, {13.0f, 13.6f}, {13.0f, 17.4f}, {7.4f, 23.0f}, {0.5f, 23.0f}, {0.0f, 22.5f}}};        // left
			static const float lowFrom[4] = {9.5f, 19.0f, 27.0f, 19.0f}; // where the darker band starts, per arm
			for (int i = 0; i < 4; ++i)
			{
				if (!inPoly(x, y, arm[i]))
					continue;
				if (!inPoly(x, y, arm[i], -1.0f))
					return edgeInk;
				if (y >= lowFrom[i])
					return lowInk;
				return topInk;
			}
			return edgeOf(edgeInk);
		});
	}

	void drawIcons(const Sheet& s, int style)
	{
		// Face buttons: 26 x 25 discs in 28 x 28 cells (Circle, Cross, Triangle, Square from x 130, 32 apart; y 80).
		// The last two numbers are a point on the symbol's stroke (the strokes alternate two palette entries).
		faceButton(s, 131, 82, 157, 107, Circle, 136, 90, style);
		faceButton(s, 163, 82, 189, 107, Cross, 176, 90, style);
		faceButton(s, 195, 82, 221, 107, Triangle, 208, 94, style);
		faceButton(s, 227, 82, 253, 107, Square, 240, 86, style);

		shoulder(s, 199, 114, "L1", "LB", style);
		shoulder(s, 199, 146, "R1", "RB", style);
		shoulder(s, 199, 178, "L2", "LT", style);
		shoulder(s, 199, 210, "R2", "RT", style);

		dpad(s, 96, 80);
	}
}

namespace
{
	std::atomic<int> g_iconStyle{kKzIconsOriginal};
	std::atomic<uint32_t> g_iconChanges{0};

	// The recorded shapes of a style (1 or 2), worked out on first use.
	const Layout& layoutFor(int style)
	{
		static std::once_flag once[2];
		static Layout layouts[2];
		const int i = style == kKzIconsXbox ? 1 : 0;
		std::call_once(once[i], [&]
		{
			const std::vector<uint32_t> blank(size_t(W) * H, 0);
			drawIcons(Sheet{blank.data(), W, nullptr, &layouts[i], nullptr}, style);
		});
		return layouts[i];
	}
}

void KzSetButtonIconStyle(int style)
{
	const int wanted = style == kKzIconsPlayStation || style == kKzIconsXbox ? style : kKzIconsOriginal;
	if (wanted != kKzIconsOriginal)
	{
		// Both now, on the caller's thread (about half a second, once, at start-up): none of it on the GS thread later.
		static std::once_flag logged;
		const auto start = std::chrono::steady_clock::now();
		layoutFor(kKzIconsPlayStation);
		layoutFor(kKzIconsXbox);
		std::call_once(logged, [&]
		{
			std::fprintf(stderr, "[icons] shapes recorded in %.0f ms\n",
				std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count());
		});
	}
	if (g_iconStyle.exchange(wanted, std::memory_order_relaxed) != wanted)
		g_iconChanges.fetch_add(1, std::memory_order_release); // after the style: a reader of the count sees it
}

int KzButtonIconStyle() { return g_iconStyle.load(std::memory_order_relaxed); }
uint32_t KzButtonIconChanges() { return g_iconChanges.load(std::memory_order_acquire); }

// uint64_t is not the same type as PCSX2's u64 on every compiler; MSVC's are both unsigned long long.
bool KzIsButtonSheet(uint64_t texHash) { return texHash == kKzIconSheetHash; }
bool KzIsPanelSheet(uint64_t texHash) { return texHash == kKzPanelSheetHash; }

// ---- the battle HUD's lettering (setting battle_hud = sharp) ----
//
// The words and digits are the artists' own pixel lettering: a dark stroke with a light highlight and grey in-between
// texels, drawn with palette indices (index 0 clear, 1..13 a ramp, 14 and 15 highlights); the 12 palettes tint one picture.
// A font re-rendered over it would lose that engraved look, so the glyphs are kept and only their steps are rounded: every
// output pixel (a quarter of a texel) takes the palette index that carries most weight among the four texels around it
// (bilinear weights, a tie keeps the texel it lies in). No colour is invented: each pixel is one of the live palette's
// own entries, so every tint, alpha value and clear texel stays as the game has it. Corners and diagonal steps round off;
// straight strokes keep their width. Only the rectangles below are touched, and each rectangle is treated on its own
// (texels beyond its edge count as the edge texel), so neighbouring art cannot bleed into a word.
namespace
{
	struct HudRect
	{
		int16_t x0, y0, x1, y1; // texels of the 512x256 sheet, end exclusive
		uint8_t inkMax;         // a word on a textured box: only where a dark texel (index 1..inkMax) is near; clear background: 15
	};

	// Cells read from the sheet's index picture (docs/k1-textures.md, "Battle HUD sheet cells").
	constexpr HudRect kHudRects[] = {
		// big serif words on clear background
		{248, 50, 312, 76, 15}, {312, 50, 383, 76, 15}, {383, 50, 501, 76, 15},    // Troops, Special, Information
		{264, 76, 285, 94, 15}, {294, 76, 336, 94, 15}, {354, 76, 394, 94, 15},    // %, Left, Unit
		{398, 76, 447, 94, 15}, {454, 76, 507, 94, 15},                            // Gone, Time
		{255, 241, 309, 256, 15}, {309, 241, 352, 256, 15}, {352, 241, 401, 256, 15}, // Horse, Rifle, Bow
		// the four command boxes
		{353, 101, 399, 116, 7}, {359, 125, 392, 140, 7}, {356, 149, 396, 164, 7}, {353, 173, 399, 188, 7}, // Defect, Bide, Build, Ambush
		// formation names on their buttons
		{257, 197, 303, 211, 7}, {306, 197, 350, 211, 7}, {353, 197, 397, 211, 7}, {405, 197, 442, 211, 7}, {449, 197, 495, 211, 7}, // Pincer Lance Anvil Reef Horns
		{256, 221, 303, 235, 7}, {305, 221, 349, 235, 7}, {352, 220, 399, 238, 7}, {402, 221, 445, 235, 7},                         // Arrow Snake Wedge Block
		// digits: 0-9 ? + (grey outline, 10 texels apart) and the small black set
		{0, 160, 120, 177, 15}, {0, 241, 80, 256, 15}, {65, 225, 81, 236, 15},
	};
}

// The live palette: the colour each index has in this build of the sheet (first texel that uses it).
static void livePalette(const uint32_t* src, int pitch, const uint8_t* idx, uint32_t* pal)
{
	bool have[16] = {};
	int found = 0;
	for (int y = 0; y < H && found < 16; ++y)
		for (int x = 0; x < W && found < 16; ++x)
		{
			const int i = idx[y * W + x] & 15;
			if (!have[i])
				have[i] = true, pal[i] = src[y * pitch + x], ++found;
		}
}

// Rounds the steps of the lettering in `rects`. Each output pixel is a quarter of a texel; only the four outer corner
// pixels of a texel can change (the inner ones always keep the texel's own index, its share of the bilinear weight is
// over one half). A corner takes its two orthogonal neighbours' index when those two agree, differ from the texel's own,
// and the diagonal texel is not the own one either (weights 25, 15, 15, 9 of 64: the pair outweighs the own texel).
static void roundHudRects(const HudRect* rects, int count, const uint32_t* pal, const uint8_t* idx, uint32_t* dst)
{
	constexpr int OW = W * S;
	for (int r = 0; r < count; ++r)
	{
		const HudRect& rc = rects[r];
		for (int ty = rc.y0; ty < rc.y1; ++ty)
			for (int tx = rc.x0; tx < rc.x1; ++tx)
			{
				uint8_t n[3][3];
				bool same = true;
				const uint8_t own = idx[std::clamp(ty, int(rc.y0), int(rc.y1) - 1) * W + std::clamp(tx, int(rc.x0), int(rc.x1) - 1)] & 15;
				for (int j = 0; j < 3; ++j)
					for (int i = 0; i < 3; ++i)
					{
						const int x = std::clamp(tx + i - 1, int(rc.x0), int(rc.x1) - 1), y = std::clamp(ty + j - 1, int(rc.y0), int(rc.y1) - 1);
						n[j][i] = idx[y * W + x] & 15;
						same = same && n[j][i] == own;
					}
				if (same)
					continue;
				for (int sj = 0; sj < 4; sj += 3)
					for (int si = 0; si < 4; si += 3)
					{
						const int hx = si == 0 ? 0 : 2, vy = sj == 0 ? 0 : 2;
						const uint8_t a = n[1][hx], b = n[vy][1], d = n[vy][hx];
						if (a != b || a == own || d == own)
							continue;
						const uint8_t c[4] = {own, a, b, d};
						bool near = false;
						for (const uint8_t v : c)
							near = near || (v >= 1 && v <= rc.inkMax);
						if (near)
							dst[size_t(ty * S + sj) * OW + tx * S + si] = pal[a];
					}
			}
	}
}

void kzDrawHudWords(const uint32_t* src, int pitch, const uint8_t* idx, uint32_t* dst)
{
	uint32_t pal[16] = {};
	livePalette(src, pitch, idx, pal);
	roundHudRects(kHudRects, int(sizeof(kHudRects) / sizeof(kHudRects[0])), pal, idx, dst);
}

// The battle unit panel's sheet (hash 72495fb895ccc3fc, 512x256, TBP 0x3840; docs/k1-textures.md "Battle unit panel sheet cells").
// Two palettes (digits brown/grey, words green/grey), one set of indices: index 0 clear, 1 the darkest ink, 2..13 a ramp, 14 and 15 highlights.
// Words on a textured button or cell (unit types, status words) change only near ink; words on clear background (stat words, digits)
// anywhere. The officer-name picture cells live on other sheets and are not touched here.
namespace
{
	struct PanelRects
	{
		HudRect r[64];
		int n = 0;
		PanelRects()
		{
			auto add = [&](int x0, int y0, int x1, int y1, int ink) { r[n++] = {int16_t(x0), int16_t(y0), int16_t(x1), int16_t(y1), uint8_t(ink)}; };
			for (int k = 0; k < 10; ++k) // Foot Spear Bow Rifle Horse Lancer Cavalry Cavalry-f Rifle-f Ninja-f: 96x22 buttons, 24 apart
				add(257, 24 * k + 2, 351, 24 * k + 20, 7);
			for (int j = 0; j < 9; ++j) // Battle Attack March Ambush Pursuit Retreat Reform Form Stock: 48x20 cells at x352
				add(354, 20 * j + 2, 399, 20 * j + 18, j == 8 ? 7 : 3);
			for (int j = 0; j < 6; ++j) // Relief Stand Firm Rest Routed ??: the same at x400
				add(402, 20 * j + 2, 447, 20 * j + 18, j == 5 ? 7 : 3);
			add(455, 0, 501, 20, 15);    // Zeal
			add(454, 24, 502, 45, 15);   // Fame
			add(455, 48, 497, 68, 15);   // Plot
			add(455, 72, 501, 92, 15);   // Task
			add(448, 97, 500, 117, 15);  // Total
			add(448, 120, 512, 140, 15); // Morale
			add(448, 143, 512, 168, 15); // Fatigue
			add(256, 240, 376, 256, 15); // digits 0-9 ? +, 10 texels apart
		}
	};
}

void kzDrawPanelWords(const uint32_t* src, int pitch, const uint8_t* idx, uint32_t* dst)
{
	static const PanelRects rects;
	uint32_t pal[16] = {};
	livePalette(src, pitch, idx, pal);
	roundHudRects(rects.r, rects.n, pal, idx, dst);
}

void kzDrawButtonSheet(const uint32_t* src, int srcPitch, uint32_t* dst, int style, int hud, const uint8_t* idx)
{
	const Sheet s{src, srcPitch, dst, nullptr, style ? &layoutFor(style) : nullptr};
	enlarge(s);
	if (style)
		drawIcons(s, style);
	if (hud && idx)
		kzDrawHudWords(src, srcPitch, idx, dst);
}

void kzDrawPanelSheet(const uint32_t* src, int srcPitch, uint32_t* dst, const uint8_t* idx)
{
	const Sheet s{src, srcPitch, dst, nullptr, nullptr};
	enlarge(s);
	if (idx)
		kzDrawPanelWords(src, srcPitch, idx, dst);
}

package com.xenogearsds.app;

import java.util.Arrays;
import java.util.List;

/**
 * A picture of few and large pixels, as the game's own are, and what the app's pages are made of: near-black behind, windows
 * of dark grey within a white line and a dull glow, orbs that turn red when chosen, a red arrow, white letters outlined in
 * dark blue. All of it is drawn here; nothing is the game's.
 */
final class PixelCanvas {
	static final int WHITE = 0xFFF4F4F8;
	static final int QUIET = 0xFF9A9CB0;
	static final int GOLD = 0xFFD8BE82;

	private static final int BACKDROP_TOP = 0xFF090A11;
	private static final int BACKDROP_BOTTOM = 0xFF020205;
	private static final int WINDOW_TOP = 0xFF303038;
	private static final int WINDOW_BOTTOM = 0xFF1E1E25;
	private static final int LINE = 0xFFEFEFEF;
	private static final int GLOW = 0xFF8A7444;
	private static final int OUTLINE = 0xFF2C1F78;
	private static final int BLACK = 0xFF000000;

	/** The orb's and the arrow's sides. */
	static final int ORB = 16;
	static final int ARROW_WIDTH = 13;
	static final int ARROW_HEIGHT = 15;
	/** How far a window's glow reaches beyond its line. */
	private static final int GLOW_REACH = 4;

	final int width;
	final int height;
	final int[] pixels;
	private final PixelFont font;

	PixelCanvas(PixelFont font, int width, int height) {
		this.font = font;
		this.width = width;
		this.height = height;
		pixels = new int[width * height];
	}

	void clear() {
		Arrays.fill(pixels, 0);
	}

	/** What is behind every page. */
	void backdrop() {
		gradient(0, 0, width, height, BACKDROP_TOP, BACKDROP_BOTTOM);
	}

	void gradient(int left, int top, int across, int down, int first, int last) {
		for (int y = 0; y < down; ++y) {
			int colour = mix(first, last, down > 1 ? (float) y / (down - 1) : 0.0f);
			for (int x = 0; x < across; ++x) {
				set(left + x, top + y, colour);
			}
		}
	}

	void window(int left, int top, int across, int down) {
		// The glow, fading outwards, over what is there.
		for (int y = -GLOW_REACH; y < down + GLOW_REACH; ++y) {
			for (int x = -GLOW_REACH; x < across + GLOW_REACH; ++x) {
				float away = outside(x, y, across, down, 3.0f);
				if (away > 0.0f && away < GLOW_REACH) {
					float share = 1.0f - away / GLOW_REACH;
					over(left + x, top + y, GLOW, 0.75f * share * share);
				}
			}
		}
		for (int y = 0; y < down; ++y) {
			int grey = mix(WINDOW_TOP, WINDOW_BOTTOM, (float) y / (down - 1));
			for (int x = 0; x < across; ++x) {
				float away = outside(x, y, across, down, 3.0f);
				if (away <= 0.0f) {
					// The line itself, and its shadow within.
					set(left + x, top + y, away > -1.0f ? LINE : away > -2.0f ? mix(grey, BLACK, 0.5f) : grey);
				}
			}
		}
	}

	/** How far a pixel is outside a rectangle with round corners; within it, how deep, below 0. */
	private static float outside(int x, int y, int across, int down, float round) {
		float awayX = Math.abs(x + 0.5f - across * 0.5f) - (across * 0.5f - round);
		float awayY = Math.abs(y + 0.5f - down * 0.5f) - (down * 0.5f - round);
		float beyond = (float) Math.hypot(Math.max(awayX, 0.0f), Math.max(awayY, 0.0f));
		return beyond + Math.min(Math.max(awayX, awayY), 0.0f) - round + 0.5f;
	}

	/** An orb, grey or, chosen, red; light from 0 to 1, or a little more for one that glows. */
	void orb(int left, int top, boolean chosen, float light) {
		float radius = ORB * 0.5f - 0.5f;
		for (int y = 0; y < ORB; ++y) {
			for (int x = 0; x < ORB; ++x) {
				float acrossX = (x + 0.5f - ORB * 0.5f) / radius;
				float acrossY = (y + 0.5f - ORB * 0.5f) / radius;
				float away = acrossX * acrossX + acrossY * acrossY;
				if (away > 1.0f) {
					continue;
				}
				// A ball lit from above on the left, with some of the light it is reflected by from below.
				float depth = (float) Math.sqrt(1.0f - away);
				float lit = Math.max(0.0f, -0.52f * acrossX - 0.60f * acrossY + 0.61f * depth);
				float below = Math.max(0.0f, 0.35f * acrossX + 0.75f * acrossY) * 0.22f;
				float shine = (float) Math.pow(lit, 22.0) * 0.9f;
				float body = 0.10f + 0.78f * lit + below;
				float red = (chosen ? 226.0f : 158.0f) * body + 255.0f * shine;
				float green = (chosen ? 34.0f : 140.0f) * body + 255.0f * shine;
				float blue = (chosen ? 28.0f : 138.0f) * body + 255.0f * shine;
				set(left + x, top + y, colour(red * light, green * light, blue * light));
			}
		}
	}

	/** The arrow that points at what is chosen, to the right; its box's corner. */
	void arrow(int left, int top) {
		for (int y = 0; y < ARROW_HEIGHT; ++y) {
			int reach = ARROW_WIDTH - 1 - Math.abs(y - ARROW_HEIGHT / 2) * (ARROW_WIDTH - 1) / (ARROW_HEIGHT / 2);
			int notch = Math.max(0, 4 - Math.abs(y - ARROW_HEIGHT / 2));
			for (int x = notch; x <= reach; ++x) {
				boolean edge = x == notch || x == reach || Math.abs(y - ARROW_HEIGHT / 2) == ARROW_HEIGHT / 2;
				float light = 1.0f - 0.6f * y / (ARROW_HEIGHT - 1);
				set(left + x, top + y, edge ? BLACK : colour(255.0f * (0.45f + 0.55f * light), 70.0f * light, 48.0f * light));
			}
		}
	}

	/** Words on one line, the top of their letters at top; each of their pixels is scale wide. */
	void text(String words, int left, int top, int colour, int scale) {
		// The outlines first, so that no letter's lies over its neighbour.
		for (int pass = 0; pass < 2; ++pass) {
			int at = left;
			for (int index = 0; index < words.length(); ++index) {
				char character = words.charAt(index);
				PixelFont.Letter letter = font.letter(character);
				if (letter != null) {
					stamp(letter, at, top, pass == 0 ? OUTLINE : colour, scale, pass == 0);
				}
				at += font.advance(character) * scale;
			}
		}
	}

	private void stamp(PixelFont.Letter letter, int left, int top, int colour, int scale, boolean outline) {
		int grown = outline ? 1 : 0;
		for (int row = 0; row < PixelFont.ROWS; ++row) {
			for (int column = 0; column < letter.width; ++column) {
				if ((letter.rows[row] >> column & 1) == 0) {
					continue;
				}
				for (int y = -grown; y < scale + grown; ++y) {
					for (int x = -grown; x < scale + grown; ++x) {
						set(left + column * scale + x, top + row * scale + y, colour);
					}
				}
			}
		}
	}

	/** Words on as many lines as they need, at most so many, the last cut short where that is not enough; the place below them. */
	int textLines(String words, int left, int top, int across, int most, int colour) {
		List<String> lines = font.lines(words, across);
		for (int index = 0; index < Math.min(lines.size(), most); ++index) {
			String line = lines.get(index);
			if (index == most - 1 && lines.size() > most) {
				while (!line.isEmpty() && font.width(line + "…") > across) {
					line = line.substring(0, line.length() - 1);
				}
				line += "…";
			}
			text(line, left, top + index * PixelFont.LINE, colour, 1);
		}
		return top + Math.min(lines.size(), most) * PixelFont.LINE;
	}

	int widthOf(String words) {
		return font.width(words);
	}

	private void set(int x, int y, int colour) {
		if (x >= 0 && y >= 0 && x < width && y < height) {
			pixels[y * width + x] = colour;
		}
	}

	private void over(int x, int y, int colour, float share) {
		if (x >= 0 && y >= 0 && x < width && y < height) {
			int under = pixels[y * width + x];
			// Over nothing, the colour's own share is what is left to see.
			pixels[y * width + x] = under >>> 24 == 0 ? Math.round(share * 255.0f) << 24 | colour & 0xFFFFFF : mix(under, colour, share);
		}
	}

	private static int colour(float red, float green, float blue) {
		return 0xFF000000 | channel(red) << 16 | channel(green) << 8 | channel(blue);
	}

	/** A channel in the 32 steps the console had. */
	private static int channel(float value) {
		int step = Math.max(0, Math.min(31, Math.round(value / 8.0f)));
		return step << 3 | step >> 2;
	}

	private static int mix(int first, int last, float share) {
		int mixed = 0xFF;
		for (int shift = 16; shift >= 0; shift -= 8) {
			int from = first >> shift & 0xFF;
			int to = last >> shift & 0xFF;
			mixed = mixed << 8 | Math.round(from + (to - from) * share);
		}
		return mixed;
	}
}

package com.xenogearsds.app;

import android.content.Context;
import android.util.Log;

import java.io.BufferedReader;
import java.io.IOException;
import java.io.InputStreamReader;
import java.nio.charset.StandardCharsets;
import java.util.ArrayList;
import java.util.HashMap;
import java.util.List;
import java.util.Map;

/** The letters of the app's own pages, read from res/raw/letters.txt: the game's own are on the discs, which these pages ask for. */
final class PixelFont {
	/** The rows a letter has, and the one the letters stand on. */
	static final int ROWS = 10;
	static final int BASE = 7;
	/** From one line of text to the next. */
	static final int LINE = 14;

	private static final int SPACE = 3;
	private static final char UNKNOWN = '?';

	/** A letter's rows, a bit for each pixel, its first column the lowest. */
	static final class Letter {
		final int width;
		final int[] rows = new int[ROWS];

		Letter(int width) {
			this.width = width;
		}
	}

	private static PixelFont font;

	private final Map<Character, Letter> letters = new HashMap<>();

	static synchronized PixelFont of(Context context) {
		if (font == null) {
			font = new PixelFont(context);
		}
		return font;
	}

	private PixelFont(Context context) {
		try (BufferedReader reader = new BufferedReader(new InputStreamReader(context.getResources().openRawResource(R.raw.letters), StandardCharsets.UTF_8))) {
			for (String line = reader.readLine(); line != null; line = reader.readLine()) {
				if (line.startsWith(">")) {
					readBlock(line.substring(1), reader);
				}
			}
		} catch (IOException failed) {
			Log.e(GameActivity.TAG, "The letters cannot be read", failed);
		}
	}

	private void readBlock(String names, BufferedReader reader) throws IOException {
		Letter[] block = new Letter[names.length()];
		for (int row = 0; row < ROWS; ++row) {
			String[] columns = reader.readLine().split(" ");
			for (int index = 0; index < block.length; ++index) {
				String pixels = columns[index];
				if (row == 0) {
					block[index] = new Letter(pixels.length());
					letters.put(names.charAt(index), block[index]);
				}
				for (int column = 0; column < pixels.length(); ++column) {
					block[index].rows[row] |= pixels.charAt(column) == '#' ? 1 << column : 0;
				}
			}
		}
	}

	/** The letter drawn for a character; null for a space. */
	Letter letter(char character) {
		if (character == ' ') {
			return null;
		}
		Letter found = letters.get(character);
		return found != null ? found : letters.get(UNKNOWN);
	}

	/** How far a character takes the next one from its own place. */
	int advance(char character) {
		Letter letter = letter(character);
		return (letter != null ? letter.width : SPACE) + 1;
	}

	/** The width of words on one line. */
	int width(String words) {
		int width = 0;
		for (int index = 0; index < words.length(); ++index) {
			width += advance(words.charAt(index));
		}
		return Math.max(width - 1, 0);
	}

	/** Words on lines at most width wide, broken between them, and within one that is wider than a line; a line break in them is kept. */
	List<String> lines(String words, int width) {
		List<String> lines = new ArrayList<>();
		for (String paragraph : words.split("\n", -1)) {
			StringBuilder line = new StringBuilder();
			for (String word : paragraph.split(" ")) {
				String rest = word;
				if (line.length() > 0 && width(line + " " + rest) > width) {
					lines.add(line.toString());
					line.setLength(0);
				}
				while (width(rest) > width) {
					int fits = 1;
					while (width(rest.substring(0, fits + 1)) <= width) {
						++fits;
					}
					lines.add(rest.substring(0, fits));
					rest = rest.substring(fits);
				}
				line.append(line.length() > 0 ? " " : "").append(rest);
			}
			lines.add(line.toString());
		}
		return lines;
	}
}

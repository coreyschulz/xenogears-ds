package com.xenogearsds.app;

import android.content.Context;

/** A display until the game draws on it: an orb that breathes, as the game's own quiet page has, and what there is to wait for. */
final class QuietPage extends PixelView {
	private String words = "";

	QuietPage(Context context) {
		super(context);
	}

	void tell(String words) {
		this.words = words;
		invalidate();
	}

	@Override
	boolean draw(PixelCanvas canvas, long milliseconds) {
		canvas.backdrop();
		int middle = canvas.height / 2;
		canvas.orb((canvas.width - PixelCanvas.ORB) / 2, middle - PixelCanvas.ORB / 2, false, 0.35f + 0.4f * pulse(milliseconds, 5000));
		if (!words.isEmpty()) {
			canvas.text(words, (canvas.width - canvas.widthOf(words)) / 2, middle + 24, PixelCanvas.QUIET, 1);
		}
		return true;
	}
}

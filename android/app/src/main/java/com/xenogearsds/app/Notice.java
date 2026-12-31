package com.xenogearsds.app;

import android.content.Context;

/** A few words at the foot of the first display, over the game, for a short while. */
final class Notice extends PixelView {
	private final Runnable end = () -> setVisibility(GONE);
	private String words = "";

	Notice(Context context) {
		super(context);
		setVisibility(GONE);
	}

	void tell(String words, long milliseconds) {
		this.words = words;
		removeCallbacks(end);
		setVisibility(VISIBLE);
		invalidate();
		postDelayed(end, milliseconds);
	}

	void end() {
		removeCallbacks(end);
		end.run();
	}

	@Override
	boolean draw(PixelCanvas canvas, long milliseconds) {
		canvas.clear();
		int across = canvas.widthOf(words) + 24;
		int left = (canvas.width - across) / 2;
		int top = canvas.height - 46;
		canvas.window(left, top, across, 24);
		canvas.text(words, left + 12, top + 8, PixelCanvas.WHITE, 1);
		return false;
	}
}

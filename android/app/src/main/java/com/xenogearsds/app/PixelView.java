package com.xenogearsds.app;

import android.content.Context;
import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.Rect;
import android.os.SystemClock;
import android.view.View;

/** A view that fills its window with a PixelCanvas, each of whose pixels is as many of the display's as the second screen's are. */
abstract class PixelView extends View {
	/** The rows a display has at least, as the second screen's 270 are four pixels each on 1080. */
	private static final int LEAST_ROWS = 240;
	private static final int USUAL_ROWS = 270;

	private final Paint paint = new Paint();
	private final Rect place = new Rect();
	private PixelCanvas canvas;
	private Bitmap picture;
	private int scale = 1;

	PixelView(Context context) {
		super(context);
		paint.setFilterBitmap(false);
	}

	/** Draws the page as it is so many milliseconds after the device's start; whether it moves, and is to be drawn again. */
	abstract boolean draw(PixelCanvas canvas, long milliseconds);

	/** A pixel of the canvas for a place in the view. */
	final int toCanvas(float viewPixels) {
		return (int) Math.floor(viewPixels / scale);
	}

	@Override
	protected void onSizeChanged(int width, int height, int oldWidth, int oldHeight) {
		super.onSizeChanged(width, height, oldWidth, oldHeight);
		if (width <= 0 || height <= 0) {
			return;
		}
		scale = Math.max(1, Math.round((float) height / USUAL_ROWS));
		while (scale > 1 && height / scale < LEAST_ROWS) {
			--scale;
		}
		canvas = new PixelCanvas(PixelFont.of(getContext()), (width + scale - 1) / scale, (height + scale - 1) / scale);
		picture = Bitmap.createBitmap(canvas.width, canvas.height, Bitmap.Config.ARGB_8888);
		place.set(0, 0, canvas.width * scale, canvas.height * scale);
	}

	@Override
	protected final void onDraw(Canvas onto) {
		if (canvas == null) {
			return;
		}
		boolean moves = draw(canvas, SystemClock.uptimeMillis());
		picture.setPixels(canvas.pixels, 0, canvas.width, 0, 0, canvas.width, canvas.height);
		onto.drawBitmap(picture, null, place, paint);
		if (moves) {
			postInvalidateOnAnimation();
		}
	}

	/** From 0 to 1 and back in period milliseconds, evenly eased. */
	static float pulse(long milliseconds, long period) {
		return 0.5f - 0.5f * (float) Math.cos(2.0 * Math.PI * (milliseconds % period) / period);
	}
}

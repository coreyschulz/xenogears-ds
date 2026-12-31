package com.xenogearsds.app;

import android.content.Context;
import android.view.InputDevice;
import android.view.KeyEvent;
import android.view.MotionEvent;

import java.util.function.IntConsumer;

/** What the player sees before the game has its discs, over the whole first display: what is needed, and three choices, for a finger or the gamepad. */
final class SetupPage extends PixelView {
	/** The choices, by the numbers the game knows them by (NativeGame.setupAnswered). */
	private static final int[] CHOICES = {R.string.setup_choose, R.string.setup_look, R.string.setup_exit};

	private static final int ROW = 26;
	private static final int COLUMN = 236;
	/** A stick or a cross pushed this far chooses the next, and is let go again below half of it. */
	private static final float PUSHED = 0.6f;

	private final IntConsumer answered;
	private String found = "";
	private int chosen;
	private int held = -1;
	private boolean pushed;
	/** The window's left edge and the first choice's middle, as last drawn. */
	private int left;
	private int choicesTop;

	SetupPage(Context context, IntConsumer answered) {
		super(context);
		this.answered = answered;
	}

	/** What the last look found that is not the game's, or what the app is busy with; empty for nothing to say. */
	void tell(String words) {
		found = words;
		invalidate();
	}

	@Override
	boolean draw(PixelCanvas canvas, long milliseconds) {
		canvas.backdrop();
		left = Math.max(20, (canvas.width - 400) / 2);
		int across = canvas.width - 2 * left;
		int top = canvas.height / 2 - 109;
		canvas.text(getResources().getString(R.string.app_name), left, top, PixelCanvas.WHITE, 2);

		int inside = left + 12;
		int words = across - 24;
		int windowTop = top + 32;
		canvas.window(left, windowTop, across, 56);
		canvas.textLines(getResources().getString(R.string.setup_needed), inside, windowTop + 9, words, 3, PixelCanvas.WHITE);

		choicesTop = windowTop + 56 + 16 + ROW / 2;
		for (int choice = 0; choice < CHOICES.length; ++choice) {
			int middle = choicesTop + choice * ROW;
			boolean lit = choice == chosen;
			canvas.orb(left + 24, middle - PixelCanvas.ORB / 2, lit, lit ? 0.85f + 0.3f * pulse(milliseconds, 2400) : 0.8f);
			if (lit) {
				canvas.arrow(left + 4 + Math.round(2.0f * pulse(milliseconds, 1200)), middle - PixelCanvas.ARROW_HEIGHT / 2);
			}
			canvas.text(getResources().getString(CHOICES[choice]), left + 47, middle - 4, lit ? PixelCanvas.WHITE : PixelCanvas.QUIET, 1);
		}
		if (!found.isEmpty()) {
			int foundLeft = left + COLUMN - 80;
			canvas.textLines(found, foundLeft, choicesTop - 4, left + across - foundLeft, 6, PixelCanvas.QUIET);
		}
		return true;
	}

	/** A key of the gamepad or a keyboard; whether it meant something here. */
	boolean key(KeyEvent event) {
		boolean down = event.getAction() == KeyEvent.ACTION_DOWN;
		switch (event.getKeyCode()) {
			case KeyEvent.KEYCODE_DPAD_UP:
				return step(down, -1);
			case KeyEvent.KEYCODE_DPAD_DOWN:
				return step(down, 1);
			// Whichever of a gamepad's face buttons its player confirms with: nothing here is to be cancelled.
			case KeyEvent.KEYCODE_BUTTON_A:
			case KeyEvent.KEYCODE_BUTTON_B:
			case KeyEvent.KEYCODE_BUTTON_START:
			case KeyEvent.KEYCODE_DPAD_CENTER:
			case KeyEvent.KEYCODE_ENTER:
			case KeyEvent.KEYCODE_SPACE:
				if (down && event.getRepeatCount() == 0) {
					answered.accept(chosen);
				}
				return true;
			default:
				return false;
		}
	}

	private boolean step(boolean down, int by) {
		if (down) {
			chosen = Math.floorMod(chosen + by, CHOICES.length);
			invalidate();
		}
		return true;
	}

	/** The gamepad's left stick, or a cross that is told as a stick is. */
	boolean motion(MotionEvent event) {
		if (!event.isFromSource(InputDevice.SOURCE_CLASS_JOYSTICK)) {
			return false;
		}
		float cross = event.getAxisValue(MotionEvent.AXIS_HAT_Y);
		float push = cross != 0.0f ? cross : event.getAxisValue(MotionEvent.AXIS_Y);
		if (!pushed && Math.abs(push) >= PUSHED) {
			pushed = true;
			step(true, push < 0.0f ? -1 : 1);
		} else if (pushed && Math.abs(push) < PUSHED / 2.0f) {
			pushed = false;
		}
		return true;
	}

	@Override
	public boolean onTouchEvent(MotionEvent event) {
		int choice = choiceAt(toCanvas(event.getX()), toCanvas(event.getY()));
		switch (event.getActionMasked()) {
			case MotionEvent.ACTION_DOWN:
				held = choice;
				if (choice >= 0) {
					chosen = choice;
				}
				break;
			case MotionEvent.ACTION_UP:
				if (held >= 0 && choice == held) {
					performClick();
				}
				held = -1;
				break;
			case MotionEvent.ACTION_CANCEL:
				held = -1;
				break;
			default:
				break;
		}
		return true;
	}

	@Override
	public boolean performClick() {
		super.performClick();
		answered.accept(chosen);
		return true;
	}

	private int choiceAt(int x, int y) {
		int choice = Math.floorDiv(y - (choicesTop - ROW / 2), ROW);
		return x >= left && x < left + COLUMN - 90 && choice >= 0 && choice < CHOICES.length ? choice : -1;
	}
}

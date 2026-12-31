package com.xenogearsds.app;

import android.app.Presentation;
import android.os.Bundle;
import android.view.Display;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.SurfaceHolder;
import android.view.SurfaceView;
import android.view.View;
import android.view.WindowManager;
import android.widget.FrameLayout;

import java.util.HashSet;
import java.util.Set;

/**
 * The game's second screen: a window over the whole of another display, with a surface the game draws on (Kit/Gpu/SecondWindow.cpp)
 * and the fingers on it told to the game.
 *
 * It takes the focus when it is touched, as any window does. One that may not would leave that display's bars to the home
 * screen behind it, which has them shown over the game. What the gamepad does then comes to this window, and goes the same way
 * as from the first one (GameActivity).
 */
final class SecondDisplay extends Presentation implements SurfaceHolder.Callback {
	private final GameActivity game;
	private final Set<Integer> fingers = new HashSet<>();
	private QuietPage quiet;

	SecondDisplay(GameActivity game, Display display) {
		super(game, display, R.style.SecondDisplay);
		this.game = game;
		// The gamepad's button that Android takes for Back closes nothing.
		setCancelable(false);
	}

	@Override
	protected void onCreate(Bundle saved) {
		super.onCreate(saved);
		getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
		SurfaceView screen = new SurfaceView(getContext());
		screen.getHolder().addCallback(this);
		screen.setOnTouchListener(this::touched);
		FrameLayout page = new FrameLayout(getContext());
		page.addView(screen);
		quiet = new QuietPage(getContext());
		page.addView(quiet);
		setContentView(page);
		SystemBars.hide(getWindow());
	}

	/** The page before the game draws, with these words, or none; null once the game does. */
	void showQuiet(String words) {
		quiet.setVisibility(words != null ? View.VISIBLE : View.GONE);
		quiet.tell(words != null ? words : "");
	}

	boolean hasFocus() {
		return getWindow() != null && getWindow().getDecorView().hasWindowFocus();
	}

	@Override
	public void surfaceCreated(SurfaceHolder holder) {
		// Offered once its size is known.
	}

	@Override
	public void surfaceChanged(SurfaceHolder holder, int format, int width, int height) {
		NativeGame.offerSurface(holder.getSurface(), width, height, getDisplay().getRefreshRate());
	}

	@Override
	public void surfaceDestroyed(SurfaceHolder holder) {
		NativeGame.withdrawSurface();
		// Nobody tells of these fingers any more.
		for (int finger : fingers) {
			NativeGame.touch(NativeGame.TOUCH_CANCELLED, finger, 0.0f, 0.0f);
		}
		fingers.clear();
	}

	private boolean touched(View screen, MotionEvent event) {
		switch (event.getActionMasked()) {
			case MotionEvent.ACTION_DOWN:
			case MotionEvent.ACTION_POINTER_DOWN:
				fingers.add(event.getPointerId(event.getActionIndex()));
				tell(NativeGame.TOUCH_DOWN, screen, event, event.getActionIndex());
				break;
			case MotionEvent.ACTION_MOVE:
				for (int index = 0; index < event.getPointerCount(); ++index) {
					tell(NativeGame.TOUCH_MOVED, screen, event, index);
				}
				break;
			case MotionEvent.ACTION_POINTER_UP:
			case MotionEvent.ACTION_UP:
				lifted(screen, event, event.getActionIndex(), (event.getFlags() & MotionEvent.FLAG_CANCELED) != 0);
				break;
			case MotionEvent.ACTION_CANCEL:
				for (int index = 0; index < event.getPointerCount(); ++index) {
					lifted(screen, event, index, true);
				}
				break;
			default:
				break;
		}
		return true;
	}

	private void lifted(View screen, MotionEvent event, int index, boolean cancelled) {
		fingers.remove(event.getPointerId(index));
		tell(cancelled ? NativeGame.TOUCH_CANCELLED : NativeGame.TOUCH_LIFTED, screen, event, index);
	}

	private static void tell(int kind, View screen, MotionEvent event, int index) {
		NativeGame.touch(kind, event.getPointerId(index), event.getX(index) / Math.max(screen.getWidth(), 1), event.getY(index) / Math.max(screen.getHeight(), 1));
	}

	@Override
	public boolean dispatchKeyEvent(KeyEvent event) {
		return game.dispatchKeyEvent(event) || super.dispatchKeyEvent(event);
	}

	@Override
	public boolean dispatchGenericMotionEvent(MotionEvent event) {
		return game.takeMotion(event) || super.dispatchGenericMotionEvent(event);
	}

	@Override
	public void onWindowFocusChanged(boolean focused) {
		super.onWindowFocusChanged(focused);
		if (focused) {
			SystemBars.hide(getWindow());
		}
		game.focusMoved();
	}
}

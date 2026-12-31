package com.xenogearsds.app;

import android.os.Handler;
import android.os.Looper;
import android.os.SystemClock;
import android.view.InputDevice;
import android.view.KeyEvent;
import android.view.MotionEvent;

import org.libsdl.app.SDLControllerManager;

import java.util.HashMap;
import java.util.HashSet;
import java.util.Map;
import java.util.Set;

/**
 * The gamepad on its way to SDL, from whichever of the game's two windows has the focus.
 *
 * As the focus moves from one window to the other, which is when a finger touches the other display, the system tells the
 * first that each button held is let go, and the second nothing of them: such a button stays held here until it is let go
 * indeed. Where the focus went to neither window, a system's page is over the game, and the gamepad is let go of altogether.
 */
final class PadInput {
	/** How long the focus is on its way from one window to the other. */
	private static final long FOCUS_MILLISECONDS = 120;

	/** Which of the game's windows has the focus. */
	enum Focus { NEITHER, FIRST, SECOND }

	interface Windows {
		Focus focus();

		/** Gives SDL a key, as its own window would. */
		void giveKey(KeyEvent event);
	}

	private final Windows windows;
	private final Handler handler = new Handler(Looper.getMainLooper());
	private final Runnable settled = this::focusSettled;
	/** The buttons held, by device and key, as they were pressed. */
	private final Map<Long, KeyEvent> held = new HashMap<>();
	/** Those of them the window that had the focus was told are let go. */
	private final Map<Long, Focus> doubted = new HashMap<>();
	/** The gamepads whose sticks were last told of away from their middle. */
	private final Set<Integer> pushed = new HashSet<>();

	PadInput(Windows windows) {
		this.windows = windows;
	}

	/** A gamepad's button; false for any other key. */
	boolean key(KeyEvent event) {
		int code = event.getKeyCode();
		if (!isButton(code) || !SDLControllerManager.isDeviceSDLJoystick(event.getDeviceId())) {
			return false;
		}
		long key = (long) event.getDeviceId() << 32 | code;
		if (event.getAction() == KeyEvent.ACTION_DOWN) {
			held.put(key, new KeyEvent(event));
			doubted.remove(key);
			windows.giveKey(event);
		} else if (event.getAction() == KeyEvent.ACTION_UP && event.isCanceled() && held.containsKey(key)) {
			doubted.put(key, windows.focus());
			focusMoved();
		} else {
			held.remove(key);
			doubted.remove(key);
			windows.giveKey(event);
		}
		return true;
	}

	/** A gamepad's sticks, triggers or cross; false for any other motion. */
	boolean motion(MotionEvent event) {
		if (!event.isFromSource(InputDevice.SOURCE_CLASS_JOYSTICK) || event.getActionMasked() != MotionEvent.ACTION_MOVE) {
			return false;
		}
		pushed.add(event.getDeviceId());
		return SDLControllerManager.handleJoystickMotionEvent(event);
	}

	/** A window of the game's lost the focus or got it. */
	void focusMoved() {
		handler.removeCallbacks(settled);
		handler.postDelayed(settled, FOCUS_MILLISECONDS);
	}

	private void focusSettled() {
		Focus now = windows.focus();
		if (now == Focus.NEITHER) {
			letGo();
			return;
		}
		// Told by the window that still has the focus, a button is let go indeed.
		for (Map.Entry<Long, Focus> each : doubted.entrySet()) {
			if (each.getValue() == now) {
				release(held.remove(each.getKey()));
			}
		}
		doubted.clear();
	}

	/** Nothing is pressed or pushed any more. */
	void letGo() {
		handler.removeCallbacks(settled);
		for (KeyEvent event : held.values()) {
			release(event);
		}
		held.clear();
		doubted.clear();
		for (int device : pushed) {
			MotionEvent middle = middleOf(device);
			SDLControllerManager.handleJoystickMotionEvent(middle);
			middle.recycle();
		}
		pushed.clear();
	}

	private void release(KeyEvent event) {
		if (event != null) {
			windows.giveKey(KeyEvent.changeAction(event, KeyEvent.ACTION_UP));
		}
	}

	/** What a gamepad tells whose sticks are in the middle. */
	private static MotionEvent middleOf(int device) {
		MotionEvent.PointerProperties[] pointer = {new MotionEvent.PointerProperties()};
		MotionEvent.PointerCoords[] axes = {new MotionEvent.PointerCoords()};
		long now = SystemClock.uptimeMillis();
		return MotionEvent.obtain(now, now, MotionEvent.ACTION_MOVE, 1, pointer, axes, 0, 0, 1.0f, 1.0f, device, 0, InputDevice.SOURCE_JOYSTICK, 0);
	}

	/** Whether Back is a gamepad's Select: some have no other key for it. */
	static boolean isSelect(KeyEvent event) {
		InputDevice device = event.getDevice();
		return device != null && device.supportsSource(InputDevice.SOURCE_GAMEPAD) && !device.hasKeys(KeyEvent.KEYCODE_BUTTON_SELECT)[0];
	}

	private static boolean isButton(int code) {
		return KeyEvent.isGamepadButton(code) || code == KeyEvent.KEYCODE_DPAD_UP || code == KeyEvent.KEYCODE_DPAD_DOWN || code == KeyEvent.KEYCODE_DPAD_LEFT
			|| code == KeyEvent.KEYCODE_DPAD_RIGHT || code == KeyEvent.KEYCODE_DPAD_CENTER || code == KeyEvent.KEYCODE_MENU || code == KeyEvent.KEYCODE_BACK;
	}
}

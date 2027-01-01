package com.xenogearsds.app;

import android.app.ActivityOptions;
import android.content.BroadcastReceiver;
import android.content.Context;
import android.content.Intent;
import android.content.IntentFilter;
import android.content.res.Configuration;
import android.hardware.display.DisplayManager;
import android.media.AudioManager;
import android.os.Build;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.os.Process;
import android.os.SystemClock;
import android.os.VibrationEffect;
import android.os.Vibrator;
import android.text.InputType;
import android.util.Log;
import android.view.Display;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.View;
import android.view.ViewGroup;
import android.view.WindowInsets;
import android.view.WindowManager;
import android.view.inputmethod.InputMethodManager;

import org.libsdl.app.SDLActivity;

import java.io.File;
import java.nio.charset.StandardCharsets;
import java.util.Arrays;
import java.util.HashSet;
import java.util.TreeSet;

/**
 * The game: SDL's activity, which draws the first screen and runs the game's thread, with the second screen on the other
 * display, the player's discs, and what else the game asks of the system. Its public methods are called by the game, from
 * threads of its own (engine/Source/WeltallSdl/Kit/AndroidHost.cpp); all else happens on the main thread.
 */
public final class GameActivity extends SDLActivity implements PadInput.Windows, DiscFolder.Told {
	static final String TAG = "XenogearsDS";

	/** Back leaves the game when it is pressed again within this time. */
	private static final long LEAVE_MILLISECONDS = 2500;
	/** How long the game has to end by itself, then. */
	private static final long END_MILLISECONDS = 3000;
	/** A start that takes longer than this says so: the first one, for which the device makes all the game draws with. */
	private static final long PATIENT_MILLISECONDS = 1200;
	/** How often the system's keyboard is looked after while the player types, how soon it stands, and how long it is asked for. */
	private static final long KEYBOARD_MILLISECONDS = 200;
	private static final long KEYBOARD_STANDS_MILLISECONDS = 1000;
	private static final long KEYBOARD_ASKED_MILLISECONDS = 5000;

	/** Whether the player had the second screen shown when the game last ran. */
	private static final String SECOND_SHOWN = "secondShown";

	private final Handler handler = new Handler(Looper.getMainLooper());
	private final PadInput pad = new PadInput(this);
	private DisplayManager displays;
	private DiscFolder discs;
	private FileTransfers transfers;
	private SaveFolder saves;
	private SetupPage setup;
	private QuietPage waiting;
	private Notice notice;
	private SecondDisplay second;

	private boolean started;
	/** The player has the second screen shown: the game's own setting, kept for the time before the game says so. */
	private boolean secondWanted;
	/** The game draws on the second display, as soon as it runs. */
	private boolean running;
	private long backPressed;
	/** The game waits for the folder the player is choosing. */
	private boolean choosing;
	/** A folder the game did not ask for, and is told of as soon as it does. */
	private File offered;
	/** The discs were looked for in the player's folder since the app's start. */
	private boolean looked;

	/** What the player types (InputType), with the system's keyboard up for it; TYPE_NULL for nothing. */
	private int typed = InputType.TYPE_NULL;
	/** Since when the keyboard has been asked for, with the focus where it is, and whether it has stood there since. */
	private long keyboardSince;
	private boolean keyboardStands;
	private final Runnable keyboardLook = this::lookAfterKeyboard;

	private final DisplayManager.DisplayListener displayListener = new DisplayManager.DisplayListener() {
		@Override
		public void onDisplayAdded(int display) {
			followSecondDisplay();
		}

		@Override
		public void onDisplayRemoved(int display) {
			followSecondDisplay();
		}

		@Override
		public void onDisplayChanged(int display) {
			followSecondDisplay();
		}
	};

	/**
	 * The Home button goes to the display touched last. Where that is the second one, its home screen comes up behind the game's
	 * second screen, and nothing seems to happen; so the game leaves the first display then, and the second screen with it.
	 */
	private final BroadcastReceiver homePressed = new BroadcastReceiver() {
		@Override
		public void onReceive(Context context, Intent intent) {
			if ("homekey".equals(intent.getStringExtra("reason")) && started && !hasWindowFocus()) {
				moveTaskToBack(true);
			}
		}
	};

	@Override
	protected String[] getLibraries() {
		// SDL is linked into it.
		return new String[] {"main"};
	}

	@Override
	protected void onCreate(Bundle saved) {
		// All the game finds as it starts, which it does on its thread once there is something to draw on, is made ready here.
		ContentFolder.unpack(this);
		super.onCreate(saved);
		if (mBrokenLibraries) {
			// SDL says so.
			return;
		}
		// Without the system's bars from the first picture on.
		setWindowStyle(true);
		getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
		setVolumeControlStream(AudioManager.STREAM_MUSIC);
		followDisplayRate(0);

		waiting = new QuietPage(this);
		waiting.tell(getString(R.string.getting_ready));
		waiting.setVisibility(View.GONE);
		cover(waiting, -1);
		handler.postDelayed(() -> waiting.setVisibility(View.VISIBLE), waiting, PATIENT_MILLISECONDS);
		notice = new Notice(this);
		cover(notice, -1);
		discs = new DiscFolder(this, this);
		// The game waits for them on its own thread, so that this page can be seen meanwhile.
		discs.giveAgain();
		transfers = new FileTransfers(this, saved);
		saves = new SaveFolder(this);
		secondWanted = getPreferences(MODE_PRIVATE).getBoolean(SECOND_SHOWN, true);
		displays = getSystemService(DisplayManager.class);
		displays.registerDisplayListener(displayListener, handler);
		followHomeButton();
	}

	/** The game's thread, from its beginning to the game's end. */
	@Override
	protected void main() {
		discs.awaitGiven();
		super.main();
	}

	@SuppressWarnings("deprecation")
	private void followHomeButton() {
		// The system alone sends this now, so nobody else's is taken.
		IntentFilter filter = new IntentFilter(Intent.ACTION_CLOSE_SYSTEM_DIALOGS);
		if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.TIRAMISU) {
			registerReceiver(homePressed, filter, Context.RECEIVER_NOT_EXPORTED);
		} else {
			registerReceiver(homePressed, filter);
		}
	}

	/** Lays a page of the app's over the first display, at its place among the others. */
	private void cover(View page, int place) {
		mLayout.addView(page, place, new ViewGroup.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));
	}

	/** The game shows something, or the setup page is to. */
	private void stopWaiting() {
		handler.removeCallbacksAndMessages(waiting);
		waiting.setVisibility(View.GONE);
	}

	@Override
	protected void onStart() {
		super.onStart();
		started = true;
		followSecondDisplay();
		// The player may have been away to put the discs there, or the other one of the two, which the game looks for when it asks for it.
		if (setup != null) {
			if (!choosing) {
				lookAgain();
			}
		} else if (running) {
			discs.refresh();
		}
	}

	@Override
	protected void onSaveInstanceState(Bundle state) {
		super.onSaveInstanceState(state);
		if (transfers != null) {
			transfers.keep(state);
		}
	}

	@Override
	protected void onStop() {
		started = false;
		// It would stay over whatever the player does there meanwhile.
		followSecondDisplay();
		pad.letGo();
		super.onStop();
	}

	@Override
	protected void onDestroy() {
		if (displays != null) {
			displays.unregisterDisplayListener(displayListener);
			unregisterReceiver(homePressed);
		}
		handler.removeCallbacksAndMessages(null);
		super.onDestroy();
		// SDL and the game are made to run once in a program, so the next start gets a new one.
		Process.killProcess(Process.myPid());
	}

	// ---- The second display

	@Override
	public void onConfigurationChanged(Configuration changed) {
		super.onConfigurationChanged(changed);
		// The system may have moved the game to the display its second screen is on.
		followSecondDisplay();
	}

	/** Shows the second screen where it is wanted and there is a display for it, and takes it away where not. */
	private void followSecondDisplay() {
		if (displays == null) {
			// The game could not be loaded.
			return;
		}
		Display display = started && secondWanted && !isFinishing() ? otherDisplay() : null;
		if (second != null && (display == null || !second.isShowing() || second.getDisplay().getDisplayId() != display.getDisplayId())) {
			SecondDisplay gone = second;
			second = null;
			gone.setOnDismissListener(null);
			gone.dismiss();
		}
		if (second != null || display == null) {
			return;
		}
		SecondDisplay shown = new SecondDisplay(this, display);
		// The system closes it when its display goes, or changes its size.
		shown.setOnDismissListener(dialog -> handler.post(this::followSecondDisplay));
		try {
			shown.show();
			second = shown;
			Log.i(TAG, "The second screen is on display " + display.getDisplayId() + ", " + display.getName());
			showQuietPage();
		} catch (WindowManager.InvalidDisplayException refused) {
			Log.w(TAG, "Nothing can be shown on display " + display.getDisplayId() + ": " + refused.getMessage());
		}
	}

	/** The display that is not the game's own. Of several the one that was there first: the device's, not a television joined to it. */
	private Display otherDisplay() {
		int own = ownDisplay().getDisplayId();
		Display first = null;
		for (Display display : displays.getDisplays(DisplayManager.DISPLAY_CATEGORY_PRESENTATION)) {
			// Some devices count the game's own among them. Displays are numbered as they come. On one that is off nobody sees the menus.
			if (display.getDisplayId() != own && display.isValid() && display.getState() != Display.STATE_OFF && (first == null || display.getDisplayId() < first.getDisplayId())) {
				first = display;
			}
		}
		return first;
	}

	@SuppressWarnings("deprecation")
	private Display ownDisplay() {
		return getWindowManager().getDefaultDisplay();
	}

	/** What the second display shows until the game draws there. */
	private void showQuietPage() {
		if (second != null) {
			second.showQuiet(running ? null : setup != null ? getString(R.string.second_waits) : "");
		}
	}

	/** Called by the game: whether there is a second display. */
	public boolean hasSecondDisplay() {
		return otherDisplay() != null;
	}

	/** Called by the game: whether it is to show anything on the second display. */
	public void useSecondDisplay(boolean use) {
		handler.post(() -> {
			secondWanted = use;
			getPreferences(MODE_PRIVATE).edit().putBoolean(SECOND_SHOWN, use).apply();
			boolean focused = second != null && second.hasFocus();
			followSecondDisplay();
			if (focused && second == null) {
				// It would go to that display's home screen, and the gamepad with it.
				takeFocus();
			}
		});
	}

	// ---- The first display's rate

	/** Called by the game: the numbers of pictures a second the first display can show, in order. */
	public int[] displayRates() {
		TreeSet<Integer> rates = new TreeSet<>();
		Display display = ownDisplay();
		Display.Mode now = display.getMode();
		for (Display.Mode mode : display.getSupportedModes()) {
			if (mode.getPhysicalWidth() == now.getPhysicalWidth() && mode.getPhysicalHeight() == now.getPhysicalHeight()) {
				rates.add(Math.round(mode.getRefreshRate()));
			}
		}
		return rates.stream().mapToInt(Integer::intValue).toArray();
	}

	/** Called by the game: how many the display is to show; 0, as many as it can. */
	public void useDisplayRate(int rate) {
		handler.post(() -> followDisplayRate(rate));
	}

	/**
	 * Asks for the display's mode of that rate, or the fastest. The game draws whatever moves between two of its own steps for
	 * each picture the display shows, so it is as smooth as the display is fast; the player may choose a slower one, which
	 * spares the battery, in the game's own options.
	 */
	private void followDisplayRate(int rate) {
		Display display = ownDisplay();
		Display.Mode now = display.getMode();
		Display.Mode best = null;
		for (Display.Mode mode : display.getSupportedModes()) {
			if (mode.getPhysicalWidth() != now.getPhysicalWidth() || mode.getPhysicalHeight() != now.getPhysicalHeight()) {
				continue;
			}
			if (best == null || distance(mode, rate) < distance(best, rate)) {
				best = mode;
			}
		}
		WindowManager.LayoutParams layout = getWindow().getAttributes();
		if (best != null && layout.preferredDisplayModeId != best.getModeId()) {
			layout.preferredDisplayModeId = best.getModeId();
			getWindow().setAttributes(layout);
			Log.i(TAG, "The first display is to show " + Math.round(best.getRefreshRate()) + " pictures a second");
		}
	}

	private static float distance(Display.Mode mode, int rate) {
		return rate > 0 ? Math.abs(mode.getRefreshRate() - rate) : -mode.getRefreshRate();
	}

	// ---- The discs

	/** Called by the game while it finds no disc: words are what it found that does not serve, in UTF-8. */
	public void showSetup(byte[] words) {
		String found = new String(words, StandardCharsets.UTF_8);
		handler.post(() -> {
			if (setup == null) {
				stopWaiting();
				setup = new SetupPage(this, this::setupAnswered);
				cover(setup, mLayout.indexOfChild(notice));
				showQuietPage();
			}
			String folder = discs.name();
			String notes = discs.playersPath(found);
			if (folder == null) {
				setup.tell(notes);
			} else if (!discs.isReadable()) {
				setup.tell(getString(R.string.setup_unreadable, folder));
			} else {
				setup.tell(getString(discs.isCutShort() ? R.string.setup_too_much : R.string.setup_nothing, folder) + (notes.isEmpty() ? "" : "\n" + notes));
				if (looked) {
					// Nothing there is the game's, so the next start does not wait for any of it.
					discs.keepPlayed();
				}
			}
			if (!looked && folder != null) {
				// A file of the folder's may have changed since the app was last used, or a card gone in.
				lookAgain();
			}
		});
	}

	/** Called by the game when it starts. */
	public void hideSetup() {
		handler.post(() -> {
			running = true;
			stopWaiting();
			showQuietPage();
			if (setup != null) {
				mLayout.removeView(setup);
				setup = null;
				mSurface.requestFocus();
			}
			if (!looked) {
				// It has what it played from last. What else is in the folder, or came since, it finds there when it asks for the other disc.
				looked = true;
				discs.refresh();
			}
		});
	}

	/** Called by the game: the files it found its discs in, one in a line, in UTF-8. */
	public void keepDiscs(byte[] files) {
		discs.keepPlayed(new String(files, StandardCharsets.UTF_8).split("\n"));
	}

	/** Called by the game, which asks the player for a disc it has not found: they may have put it into their folder meanwhile. */
	public void lookThroughDiscs() {
		discs.refreshNow();
	}

	private void setupAnswered(int choice) {
		if (choice == NativeGame.LOOK_AGAIN) {
			lookAgain();
		} else {
			NativeGame.setupAnswered(choice);
		}
	}

	private void lookAgain() {
		looked = true;
		if (discs.name() == null) {
			// In the app's own folder.
			NativeGame.setupAnswered(NativeGame.LOOK_AGAIN);
			return;
		}
		setup.tell(getString(R.string.setup_looking, discs.name()));
		discs.refresh();
	}

	/** Called by the game, for the setup page or its own options: the player is to choose the folder their discs are in. */
	public void chooseDiscFolder() {
		handler.post(() -> {
			choosing = true;
			if (offered != null) {
				File folder = offered;
				offered = null;
				folderChosen(folder);
			} else {
				discs.choose();
			}
		});
	}

	@Override
	protected void onActivityResult(int request, int result, Intent answer) {
		if (discs != null && discs.answered(request, answer)) {
			if (setup != null && answer != null) {
				setup.tell(getString(R.string.setup_looking_first));
			}
			return;
		}
		if (transfers != null && transfers.answered(request, answer)) {
			return;
		}
		if (saves != null && saves.answered(request, answer, discs, NativeGame::saveFolderChosen)) {
			return;
		}
		super.onActivityResult(request, result, answer);
	}

	@Override
	public void folderChosen(File folder) {
		looked = true;
		if (choosing) {
			choosing = false;
			NativeGame.folderChosen(folder != null ? folder.getPath().getBytes(StandardCharsets.UTF_8) : new byte[0]);
			if (folder == null && setup != null) {
				lookAgain();
			}
		} else if (folder != null) {
			// The system ended the program that asked, to have room for its picker.
			offer(folder);
		}
	}

	@Override
	public void folderRefreshed(File folder) {
		// While the player chooses another, the game waits for that; while it runs, it looks there itself when it asks for a disc.
		if (setup != null && !choosing) {
			offer(folder);
		}
	}

	/** Has the game ask for a folder, to tell it of this one: its settings may name another, where they were brought from elsewhere. */
	private void offer(File folder) {
		offered = folder;
		NativeGame.setupAnswered(NativeGame.CHOOSE_FOLDER);
	}

	@Override
	public void noPicker() {
		folderChosen(null);
		notice.tell(getString(R.string.no_picker), 2 * LEAVE_MILLISECONDS);
	}

	// ---- Files brought in and out

	/** Called by the game: it listens to what the transfers tell from now on. */
	public void hearTransfers() {
		transfers.begin();
	}

	/** Called by the game: opens the picker for a transfer (FileTransfers.start); words are in UTF-8. */
	public void startTransfer(int kind, byte[] path, byte[] name) {
		handler.post(() -> transfers.start(kind, new String(path, StandardCharsets.UTF_8), new String(name, StandardCharsets.UTF_8)));
	}

	/** Called by the game: a file picked before opened again by its address, or -1. */
	public int openPicked(byte[] address) {
		return transfers.open(new String(address, StandardCharsets.UTF_8));
	}

	/** Called by the game: the addresses, one in a line, of the files picked that it reads again another time. */
	public void keepPicked(byte[] addresses) {
		transfers.keepOnly(new HashSet<>(Arrays.asList(new String(addresses, StandardCharsets.UTF_8).split("\n"))));
	}

	// ---- The folder the saves are kept in step with

	/** Called by the game: what tells the folder from any other, and in the next line where the player finds it, in UTF-8; empty while there is none. */
	public byte[] saveFolder() {
		return saves.describe().getBytes(StandardCharsets.UTF_8);
	}

	/** Called by the game, for its own options: the player is to choose it. */
	public void chooseSaveFolder() {
		handler.post(() -> {
			if (!saves.choose()) {
				notice.tell(getString(R.string.no_picker), 2 * LEAVE_MILLISECONDS);
				NativeGame.saveFolderChosen();
			}
		});
	}

	/** Called by the game: the player gave it up. */
	public void forgetSaveFolder() {
		saves.forget();
	}

	/** Called by the game, from a thread it has for this, as the three below: the paths of the files in it, one in a line; null where it cannot be looked through. */
	public byte[] listSaveFolder() {
		String files = saves.list();
		return files != null ? files.getBytes(StandardCharsets.UTF_8) : null;
	}

	/** Called by the game: what the file at a path in it holds, or null. */
	public byte[] readSaveFolder(byte[] path) {
		return saves.read(new String(path, StandardCharsets.UTF_8));
	}

	/** Called by the game: whether the file could be written. */
	public boolean writeSaveFolder(byte[] path, byte[] bytes) {
		return saves.write(new String(path, StandardCharsets.UTF_8), bytes);
	}

	/** Called by the game: whether the file could be removed. */
	public boolean removeSaveFolder(byte[] path) {
		return saves.remove(new String(path, StandardCharsets.UTF_8));
	}

	// ---- Buttons

	@Override
	public boolean dispatchKeyEvent(KeyEvent event) {
		if (mBrokenLibraries) {
			return super.dispatchKeyEvent(event);
		}
		if (event.getKeyCode() == KeyEvent.KEYCODE_BACK && !PadInput.isSelect(event)) {
			if (event.getAction() == KeyEvent.ACTION_UP && !event.isCanceled()) {
				back();
			}
			return true;
		}
		return setup != null && setup.key(event) || pad.key(event) || super.dispatchKeyEvent(event);
	}

	@Override
	public boolean dispatchGenericMotionEvent(MotionEvent event) {
		return takeMotion(event) || super.dispatchGenericMotionEvent(event);
	}

	/** What a gamepad's sticks and cross did, in either window; false for anything else. */
	boolean takeMotion(MotionEvent event) {
		return !mBrokenLibraries && (setup != null && setup.motion(event) || pad.motion(event));
	}

	@Override
	public void onWindowFocusChanged(boolean focused) {
		super.onWindowFocusChanged(focused);
		focusMoved();
	}

	/** Brings the focus back from the second display, as a touch on the first would. */
	private void takeFocus() {
		ActivityOptions options = ActivityOptions.makeBasic();
		options.setLaunchDisplayId(ownDisplay().getDisplayId());
		startActivity(new Intent(this, GameActivity.class), options.toBundle());
	}

	/** One of the game's two windows got the focus or lost it. */
	void focusMoved() {
		pad.focusMoved();
		askForKeyboard();
	}

	@Override
	public PadInput.Focus focus() {
		return hasWindowFocus() ? PadInput.Focus.FIRST : second != null && second.hasFocus() ? PadInput.Focus.SECOND : PadInput.Focus.NEITHER;
	}

	@Override
	public void giveKey(KeyEvent event) {
		handleKeyEvent(mSurface, event.getKeyCode(), event, null);
	}

	/** Back leaves the game, pressed twice: once is easily done by mistake, and the game is saved only where its player saves it. */
	private void back() {
		long now = SystemClock.uptimeMillis();
		if (backPressed != 0 && now - backPressed <= LEAVE_MILLISECONDS) {
			nativeSendQuit();
			handler.postDelayed(this::finish, END_MILLISECONDS);
			return;
		}
		backPressed = now;
		notice.tell(getString(R.string.back_again), LEAVE_MILLISECONDS);
	}

	// ---- Typing

	/** Called by the game: what the player types, 1 a name and 2 a password, for which the system's keyboard is up; 0 once it is nothing any more. */
	public void type(int what) {
		handler.post(() -> {
			if (what == 0) {
				typed = InputType.TYPE_NULL;
				handler.removeCallbacks(keyboardLook);
				sendCommand(COMMAND_TEXTEDIT_HIDE, null);
				return;
			}
			typed = InputType.TYPE_CLASS_TEXT | (what == 2 ? InputType.TYPE_TEXT_VARIATION_PASSWORD : InputType.TYPE_TEXT_FLAG_NO_SUGGESTIONS);
			// The letters go to a field of SDL's, which may be open for the other kind.
			showTextInput(typed, 0, 0, 0, 0);
			handler.post(() -> getSystemService(InputMethodManager.class).restartInput(mTextEdit));
			askForKeyboard();
		});
	}

	private void askForKeyboard() {
		keyboardSince = SystemClock.uptimeMillis();
		keyboardStands = false;
		handler.removeCallbacks(keyboardLook);
		if (typed != InputType.TYPE_NULL) {
			handler.post(keyboardLook);
		}
	}

	/**
	 * The system's keyboard is there for the first window alone, and only while that has the focus, which a touch on the second
	 * screen takes away. So the focus is brought back as long as the player types, and the keyboard asked for until it stands.
	 * Where it is gone after that, the player has closed it, and types nothing any more.
	 */
	private void lookAfterKeyboard() {
		if (!started) {
			// The focus asks again as it comes back.
			return;
		}
		long since = SystemClock.uptimeMillis() - keyboardSince;
		if (!hasWindowFocus()) {
			if (second != null && second.hasFocus()) {
				takeFocus();
			}
		} else if (since >= KEYBOARD_STANDS_MILLISECONDS && isKeyboardUp()) {
			keyboardStands = true;
		} else if (keyboardStands) {
			onNativeKeyboardFocusLost();
			return;
		} else if (since < KEYBOARD_ASKED_MILLISECONDS) {
			// At first whatever is told: with the focus just back, that is of a keyboard on its way down. SDL takes its field the focus as the game goes on.
			mTextEdit.requestFocus();
			getSystemService(InputMethodManager.class).showSoftInput(mTextEdit, 0);
		}
		handler.postDelayed(keyboardLook, KEYBOARD_MILLISECONDS);
	}

	private boolean isKeyboardUp() {
		if (Build.VERSION.SDK_INT < Build.VERSION_CODES.R) {
			// Nobody tells there: asked for a while, it is.
			return true;
		}
		WindowInsets insets = getWindow().getDecorView().getRootWindowInsets();
		return insets != null && insets.isVisible(WindowInsets.Type.ime());
	}

	// ---- What else the game asks for

	/** Called by the game, from a thread it has for this: the page at an address (WebFetch.fetch). */
	public byte[] fetch(byte[] address, byte[] agent, byte[] form, int seconds) {
		return WebFetch.fetch(address, agent, form, seconds);
	}

	/** Called by the game for a touch on one of the controls it draws on the first display. */
	public void vibrateForTouch() {
		Vibrator vibrator = getSystemService(Vibrator.class);
		if (vibrator != null && vibrator.hasVibrator()) {
			vibrator.vibrate(VibrationEffect.createPredefined(VibrationEffect.EFFECT_TICK));
		}
	}
}

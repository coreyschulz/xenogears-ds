package com.xenogearsds.app;

import android.view.Surface;

/**
 * What the activity tells the game, on the main thread but for folderChosen, saveFolderChosen, giveFile, transferTold and linkPack, which any may
 * call. The game's side is engine/Source/WeltallSdl/Kit/AndroidHost.cpp and src/main/cpp/GivenDiscs.cpp; what the game asks of the
 * activity are methods of GameActivity.
 */
final class NativeGame {
	/** What a finger did on the second display. */
	static final int TOUCH_DOWN = 0;
	static final int TOUCH_MOVED = 1;
	static final int TOUCH_LIFTED = 2;
	static final int TOUCH_CANCELLED = 3;

	/** The setup page's choices. */
	static final int CHOOSE_FOLDER = 0;
	static final int LOOK_AGAIN = 1;
	static final int EXIT = 2;

	private NativeGame() {}

	/** The second display has a surface to draw on, of this size, and shows so many pictures a second. */
	static native void offerSurface(Surface surface, int width, int height, float rate);

	/** That surface goes: nothing draws on it any more once this returns. */
	static native void withdrawSurface();

	/** A finger on the second display, by its number; its place from 0 to 1 of the display's width and height. */
	static native void touch(int kind, int finger, float x, float y);

	/** The choice the player made on the setup page. */
	static native void setupAnswered(int choice);

	/** The folder that stands for the one the player chose, in UTF-8; empty where they chose none. */
	static native void folderChosen(byte[] folder);

	/** The player chose the folder their saves are kept in step with, or closed the picker; the game asks which (GameActivity.saveFolder). */
	static native void saveFolderChosen();

	/** An open file, the game's from now on, that the empty file at path (UTF-8) stands for. */
	static native void giveFile(byte[] path, int descriptor);

	/** How far a transfer of files is, by the numbers FileTransfers has them by; words in UTF-8, detail for the log. */
	static native void transferTold(int kind, int state, int failure, byte[] name, int file, int files, long copied, long total, byte[] detail);

	/** A zip picked for a mod, open and the game's from now on: whether it reads it by its address from now on, instead of having it unpacked. */
	static native boolean linkPack(int descriptor, byte[] name, byte[] address);
}

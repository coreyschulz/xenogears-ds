package com.xenogearsds.app;

import android.os.Build;
import android.view.View;
import android.view.Window;
import android.view.WindowInsets;
import android.view.WindowInsetsController;
import android.view.WindowManager;

/** The system's bars, which a window of the game's has its display without; a swipe from the edge shows them for a while. */
final class SystemBars {
	private SystemBars() {}

	static void hide(Window window) {
		if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
			WindowManager.LayoutParams layout = window.getAttributes();
			layout.layoutInDisplayCutoutMode = WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_ALWAYS;
			window.setAttributes(layout);
			window.setDecorFitsSystemWindows(false);
			WindowInsetsController bars = window.getDecorView().getWindowInsetsController();
			if (bars != null) {
				bars.setSystemBarsBehavior(WindowInsetsController.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE);
				bars.hide(WindowInsets.Type.systemBars());
			}
		} else {
			hideAsBefore(window);
		}
	}

	@SuppressWarnings("deprecation")
	private static void hideAsBefore(Window window) {
		window.getDecorView().setSystemUiVisibility(View.SYSTEM_UI_FLAG_FULLSCREEN | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION | View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY
			| View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN | View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION | View.SYSTEM_UI_FLAG_LAYOUT_STABLE);
	}
}

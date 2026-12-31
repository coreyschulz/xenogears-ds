package com.xenogearsds.app;

import android.app.Activity;
import android.app.ActivityOptions;
import android.content.Intent;
import android.os.Bundle;
import android.view.Display;

/**
 * What the player starts, from a home screen on either display. The game belongs on the first one, whichever it is started
 * from, with the other one left to its second screen.
 */
public final class LaunchActivity extends Activity {
	@Override
	protected void onCreate(Bundle saved) {
		super.onCreate(saved);
		ActivityOptions options = ActivityOptions.makeBasic();
		options.setLaunchDisplayId(Display.DEFAULT_DISPLAY);
		startActivity(new Intent(this, GameActivity.class).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK), options.toBundle());
		finish();
	}
}

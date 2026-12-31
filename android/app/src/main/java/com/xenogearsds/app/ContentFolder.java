package com.xenogearsds.app;

import android.content.Context;
import android.content.pm.PackageInfo;
import android.content.pm.PackageManager;
import android.content.res.AssetManager;
import android.util.Log;

import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.util.Arrays;

/** The files the game reads beside itself, which an APK holds as assets, as the folder of plain files the game looks for (Kit/ProgramFolders.cpp). */
final class ContentFolder {
	private static final String NAME = "Content";
	/** In the folder, the install it was unpacked from: written last, so that a folder with it is whole. */
	private static final String MARK = ".unpacked";

	private ContentFolder() {}

	/** Unpacks the files where they are not there yet, or an update brought others. */
	static void unpack(Context context) {
		File folder = new File(context.getFilesDir(), NAME);
		File fresh = new File(context.getFilesDir(), NAME + ".new");
		File old = new File(context.getFilesDir(), NAME + ".old");
		try {
			byte[] install = installOf(context).getBytes(StandardCharsets.UTF_8);
			File mark = new File(folder, MARK);
			if (mark.isFile() && Arrays.equals(Files.readAllBytes(mark.toPath()), install)) {
				return;
			}
			// Made whole beside the old one and then named as it, so that an unpacking cut short leaves no half of a folder.
			delete(fresh);
			delete(old);
			copy(context.getAssets(), NAME, fresh);
			Files.write(new File(fresh, MARK).toPath(), install);
			if (folder.exists() && !folder.renameTo(old)) {
				throw new IOException("the old files stay in the way");
			}
			if (!fresh.renameTo(folder)) {
				throw new IOException("the new files cannot be named");
			}
			delete(old);
		} catch (IOException | PackageManager.NameNotFoundException failed) {
			// The game is played without them all the same, and the next start tries again.
			Log.e(GameActivity.TAG, "The game's own files are not unpacked", failed);
		}
	}

	private static String installOf(Context context) throws PackageManager.NameNotFoundException {
		PackageInfo app = context.getPackageManager().getPackageInfo(context.getPackageName(), 0);
		return app.getLongVersionCode() + " " + app.lastUpdateTime;
	}

	private static void copy(AssetManager assets, String from, File to) throws IOException {
		String[] names = assets.list(from);
		if (names == null || names.length == 0) {
			try (InputStream in = assets.open(from); OutputStream out = new FileOutputStream(to)) {
				byte[] piece = new byte[1 << 16];
				for (int count = in.read(piece); count > 0; count = in.read(piece)) {
					out.write(piece, 0, count);
				}
			}
			return;
		}
		if (!to.mkdirs()) {
			throw new IOException("no folder can be made at " + to);
		}
		for (String name : names) {
			copy(assets, from + "/" + name, new File(to, name));
		}
	}

	static void delete(File file) {
		File[] within = file.listFiles();
		if (within != null) {
			for (File one : within) {
				delete(one);
			}
		}
		if (file.exists() && !file.delete()) {
			Log.w(GameActivity.TAG, "Cannot be deleted: " + file);
		}
	}
}

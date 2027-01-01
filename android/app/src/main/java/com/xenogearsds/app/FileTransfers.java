package com.xenogearsds.app;

import android.app.Activity;
import android.content.ActivityNotFoundException;
import android.content.ContentResolver;
import android.content.Intent;
import android.content.UriPermission;
import android.database.Cursor;
import android.net.Uri;
import android.os.Bundle;
import android.os.ParcelFileDescriptor;
import android.os.SystemClock;
import android.provider.DocumentsContract;
import android.provider.OpenableColumns;
import android.system.ErrnoException;
import android.system.Os;
import android.system.OsConstants;
import android.system.StructStatVfs;
import android.util.Log;

import java.io.BufferedInputStream;
import java.io.BufferedOutputStream;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileNotFoundException;
import java.io.FileOutputStream;
import java.io.FilterInputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.nio.charset.StandardCharsets;
import java.util.ArrayDeque;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.List;
import java.util.Set;
import java.util.concurrent.CountDownLatch;
import java.util.concurrent.ExecutionException;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;
import java.util.concurrent.Future;
import java.util.regex.Matcher;
import java.util.regex.Pattern;
import java.util.zip.ZipEntry;
import java.util.zip.ZipInputStream;
import java.util.zip.ZipOutputStream;

/**
 * The player's files brought into the game and out of it through the system's own pickers, where nobody else reaches the app's
 * folders: a memory card's image, a save or a mod copied in, the saves, the logs or a card written to a file the player names.
 * One at a time, on a thread of its own while the game goes on, which is told how far it is (NativeGame.transferTold). What it
 * does, and with which files, follows Weltall's own for Android (MIT, engine/LICENSE).
 */
final class FileTransfers {
	private static final int REQUEST = 0x4654;

	/** What a transfer does, by the game's numbers for it (EDeviceTransfer in Menu/MenuDeviceFiles.h). */
	private static final int BACK_UP = 1;
	private static final int RESTORE = 2;
	private static final int LOG = 3;
	private static final int IMPORT_FILE = 4;
	private static final int CARD_IMAGE = 5;
	private static final int MOD_ZIP = 6;
	private static final int MOD_FOLDER = 7;

	/** How far it is (ETransferState). */
	private static final int COPYING = 2;
	private static final int DONE = 3;
	private static final int CANCELLED = 4;
	private static final int FAILED = 5;

	/** Why it failed (ETransferFailure). */
	private static final int NO_ROOM = 1;
	private static final int UNREADABLE = 2;
	private static final int UNWRITABLE = 3;
	private static final int NOT_A_BACKUP = 4;
	private static final int NO_PICKER = 5;
	private static final int NOT_A_MOD = 6;
	private static final int NOT_A_ZIP = 7;
	private static final int NO_SAVES = 9;

	/** A save in a backup, after the folder the saves were packed with, if any; those of the Japanese edition have one of their own. */
	private static final Pattern SAVE = Pattern.compile("(.*?/)??(?:Japan/)?Card[1-8]/No[0-9][0-9]\\.sav");
	/** The game is told no more often than this, in milliseconds. */
	private static final long TOLD_EVERY = 100;
	/** How many of a folder's files are copied at once: the system takes a while to open each. */
	private static final int COPIERS = 6;
	/** No memory card's image and no save is as long. Of a longer file its beginning is copied in, which tells the game as well that it is neither. */
	private static final long LONGEST_IMPORT = 1 << 20;
	/** Where a backup is unpacked: beside the saves, on the same storage, for its files to be put in their places at once. */
	private static final String RESTORING = ".Restoring";
	/** What is packed, in the app's cache, until the whole of it is there. */
	private static final String PACKED = "Packed.zip";

	private static final String KIND = "transferKind";
	private static final String PATH = "transferPath";

	/** Why a transfer goes no further, and the file it was at. */
	private static final class Stopped extends Exception {
		final int reason;
		final String name;

		Stopped(int reason, String name, Exception cause) {
			super(cause);
			this.reason = isFull(cause) ? NO_ROOM : reason;
			this.name = name;
		}

		Stopped(int reason, String name, String why) {
			super(why);
			this.reason = reason;
			this.name = name;
		}

		private static boolean isFull(Throwable cause) {
			for (Throwable one = cause; one != null; one = one.getCause()) {
				if (one instanceof ErrnoException && ((ErrnoException) one).errno == OsConstants.ENOSPC) {
					return true;
				}
			}
			return false;
		}
	}

	/** How much is copied, from any of the threads that copy. */
	private static final class Progress {
		private final int kind;
		private final int files;
		private final long total;
		private long copied;
		private long told;
		private volatile boolean stopped;

		Progress(int kind, int files, long total) {
			this.kind = kind;
			this.files = files;
			this.total = total;
		}

		synchronized void copied(String name, int file, long bytes) {
			copied += bytes;
			at(name, file, copied);
		}

		/** So many bytes are copied by now; told where the last time is long enough ago. */
		synchronized void at(String name, int file, long bytes) {
			copied = bytes;
			long now = SystemClock.uptimeMillis();
			if (now - told >= TOLD_EVERY) {
				told = now;
				tell(kind, COPYING, 0, name, file, files, copied, total, "");
			}
		}

		synchronized void done(String name) {
			tell(kind, DONE, 0, name, files, files, copied, total, "");
		}
	}

	private final Activity game;
	private final ContentResolver resolver;
	private final ExecutorService worker = Executors.newSingleThreadExecutor(work -> new Thread(work, "FileTransfers"));
	/** Open once the game listens. */
	private final CountDownLatch heard = new CountDownLatch(1);

	/** What the picker that is open is for. */
	private int kind;
	private String path;

	/** Saved is the state of an activity the system ended, which its picker's answer may come after. */
	FileTransfers(Activity game, Bundle saved) {
		this.game = game;
		resolver = game.getContentResolver();
		if (saved != null) {
			kind = saved.getInt(KIND);
			path = saved.getString(PATH);
		}
	}

	void keep(Bundle state) {
		state.putInt(KIND, kind);
		state.putString(PATH, path);
	}

	/**
	 * The game listens from now on. The picker's answer may be there before it does, where the system ended the program that asked
	 * and started another for the answer: the transfer waits until then, for the game to hear of it and to add the mod copied in.
	 */
	void begin() {
		heard.countDown();
	}

	/** Opens the picker for a transfer: path is the folder files go into or come from, or the file copied out; name what is written is to be called. */
	void start(int kind, String path, String name) {
		this.kind = kind;
		this.path = path;
		Intent picker;
		if (kind == MOD_FOLDER) {
			picker = new Intent(Intent.ACTION_OPEN_DOCUMENT_TREE);
		} else if (kind == BACK_UP || kind == LOG || kind == CARD_IMAGE) {
			picker = new Intent(Intent.ACTION_CREATE_DOCUMENT).addCategory(Intent.CATEGORY_OPENABLE).putExtra(Intent.EXTRA_TITLE, name);
			// A card's image keeps the name it has: with a type of its own it would get another ending.
			picker.setType(kind == CARD_IMAGE ? "application/octet-stream" : "application/zip");
		} else {
			// Of any type: a file that does not serve is told of, where one shown grey would leave the player wondering.
			picker = new Intent(Intent.ACTION_OPEN_DOCUMENT).addCategory(Intent.CATEGORY_OPENABLE).setType("*/*");
			picker.addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION | Intent.FLAG_GRANT_PERSISTABLE_URI_PERMISSION);
		}
		try {
			game.startActivityForResult(picker, REQUEST);
		} catch (ActivityNotFoundException none) {
			dropImage(kind, path);
			tell(kind, FAILED, NO_PICKER, "", 0, 0, 0, 0, none.toString());
		}
	}

	/** A card's image was made to be copied out, and goes where it is not. */
	private static void dropImage(int asked, String path) {
		if (asked == CARD_IMAGE && path != null) {
			ContentFolder.delete(new File(path));
		}
	}

	/** The picker's answer; false where it was another's. */
	boolean answered(int request, Intent answer) {
		if (request != REQUEST) {
			return false;
		}
		int asked = kind;
		String folder = path;
		Uri picked = answer != null ? answer.getData() : null;
		if (picked == null || folder == null) {
			dropImage(asked, folder);
			tell(asked, CANCELLED, 0, "", 0, 0, 0, 0, "");
			return true;
		}
		worker.execute(() -> {
			try {
				heard.await();
				run(asked, new File(folder), picked);
			} catch (InterruptedException never) {
				Thread.currentThread().interrupt();
			}
		});
		return true;
	}

	private void run(int asked, File file, Uri picked) {
		// The picker makes a new file empty, and that goes where nothing comes of it. One the player had before stays.
		boolean made = (asked == BACK_UP || asked == LOG || asked == CARD_IMAGE) && lengthOf(picked) == 0;
		Stopped failure;
		try {
			carryOut(asked, file, picked);
			return;
		} catch (Stopped stopped) {
			failure = stopped;
		} catch (RuntimeException failed) {
			Log.e(GameActivity.TAG, "A transfer failed", failed);
			failure = new Stopped(UNREADABLE, "", failed);
		}
		if (made) {
			discard(picked);
		}
		tell(asked, FAILED, failure.reason, failure.name, 0, 0, 0, 0, String.valueOf(failure.getMessage()));
	}

	private void carryOut(int asked, File file, Uri picked) throws Stopped {
		switch (asked) {
		case BACK_UP:
		case LOG:
			pack(asked, file, picked);
			break;
		case RESTORE:
			restore(file, picked);
			break;
		case IMPORT_FILE:
			copyIn(file, picked);
			break;
		case CARD_IMAGE:
			copyOut(file, picked);
			break;
		case MOD_ZIP:
			unpack(file, picked);
			break;
		case MOD_FOLDER:
			copyFolder(file, picked);
			break;
		default:
			throw new Stopped(UNREADABLE, "", "there is no transfer " + asked);
		}
	}

	private static void tell(int kind, int state, int failure, String name, int file, int files, long copied, long total, String detail) {
		NativeGame.transferTold(kind, state, failure, bytes(name), file, files, copied, total, bytes(detail));
	}

	private static byte[] bytes(String text) {
		return text.getBytes(StandardCharsets.UTF_8);
	}

	// ---- Files picked before

	/** Opens a file picked before again, by its address; -1 where it is not to be had. From any thread. */
	int open(String address) {
		Uri file = Uri.parse(address);
		if (!ContentResolver.SCHEME_CONTENT.equals(file.getScheme())) {
			return -1;
		}
		try (ParcelFileDescriptor open = resolver.openFileDescriptor(file, "r")) {
			return open != null ? open.detachFd() : -1;
		} catch (IOException | RuntimeException gone) {
			Log.w(GameActivity.TAG, "A file picked before cannot be opened: " + gone.getMessage());
			return -1;
		}
	}

	/** Gives back the permission to read every file but those at these addresses. Those of the disc folder and the save folder are folders', and stay. */
	void keepOnly(Set<String> addresses) {
		for (UriPermission permission : resolver.getPersistedUriPermissions()) {
			if (!DocumentsContract.isTreeUri(permission.getUri()) && !addresses.contains(permission.getUri().toString())) {
				forget(permission.getUri());
			}
		}
	}

	private void forget(Uri file) {
		try {
			resolver.releasePersistableUriPermission(file, Intent.FLAG_GRANT_READ_URI_PERMISSION);
		} catch (SecurityException none) {
			Log.w(GameActivity.TAG, "There was no permission to give back: " + none.getMessage());
		}
	}

	// ---- One file

	/** The file picked copied into folder, by the name it has. */
	private void copyIn(File folder, Uri picked) throws Stopped {
		String name = nameOf(picked);
		Progress progress = new Progress(IMPORT_FILE, 1, Math.min(sizeOf(picked), LONGEST_IMPORT));
		makeFolder(folder, name);
		try (InputStream in = new Counted(read(picked, name), LONGEST_IMPORT)) {
			put(in, new File(folder, name), name, 1, progress);
		} catch (IOException failed) {
			throw new Stopped(UNREADABLE, name, failed);
		}
		progress.done(name);
	}

	/** File, which was made for this, copied to the one the player named and deleted. */
	private void copyOut(File file, Uri picked) throws Stopped {
		String name = nameOf(picked);
		Progress progress = new Progress(CARD_IMAGE, 1, file.length());
		try {
			write(file, picked, name, progress);
		} finally {
			ContentFolder.delete(file);
		}
		progress.done(name);
	}

	// ---- Backups

	/** Every file below folder packed, by its path there, and then the whole written into the one the player named, which may be their last backup. */
	private void pack(int asked, File folder, Uri picked) throws Stopped {
		List<File> files = new ArrayList<>();
		collect(folder, files);
		int under = folder.getPath().length() + 1;
		long total = 0;
		boolean saves = false;
		for (File file : files) {
			total += file.length();
			saves |= SAVE.matcher(file.getPath().substring(under)).matches();
		}
		String backup = nameOf(picked);
		if (asked == BACK_UP && !saves) {
			throw new Stopped(NO_SAVES, backup, "there is no save to back up");
		}
		Progress progress = new Progress(asked, files.size(), total);
		File packed = new File(game.getCacheDir(), PACKED);
		try {
			try (ZipOutputStream zip = new ZipOutputStream(new BufferedOutputStream(create(packed, backup)))) {
				for (int file = 0; file < files.size(); ++file) {
					String name = files.get(file).getPath().substring(under);
					try (InputStream in = read(files.get(file), name)) {
						zip.putNextEntry(new ZipEntry(name));
						copy(in, zip, name, file + 1, progress);
						zip.closeEntry();
					}
				}
			} catch (IOException failed) {
				throw new Stopped(UNWRITABLE, backup, failed);
			}
			write(packed, picked, backup, new Progress(asked, 1, packed.length()));
		} finally {
			ContentFolder.delete(packed);
		}
		progress.done(backup);
	}

	private static void collect(File folder, List<File> files) {
		File[] within = folder.listFiles((parent, name) -> !name.startsWith("."));
		if (within == null) {
			return;
		}
		Arrays.sort(within);
		for (File file : within) {
			if (file.isDirectory()) {
				collect(file, files);
			} else {
				files.add(file);
			}
		}
	}

	/**
	 * A backup's files put in the places of those of the same names below folder, once all of them are unpacked: one that breaks
	 * off leaves what is there as it was. It is read to its end first: where a name is not safe, or none is a save's, nothing is
	 * written. One that was packed with its folder (Saves/Card1/No01.sav) gives what is in that; what is hidden is left out.
	 */
	private void restore(File folder, Uri picked) throws Stopped {
		String backup = nameOf(picked);
		String within = null;
		List<String> names = new ArrayList<>();
		List<Long> sizes = new ArrayList<>();
		byte[] piece = new byte[1 << 16];
		try (ZipInputStream zip = new ZipInputStream(new BufferedInputStream(read(picked, backup)))) {
			for (ZipEntry entry = zip.getNextEntry(); entry != null; entry = zip.getNextEntry()) {
				if (entry.isDirectory()) {
					continue;
				}
				if (!isSafe(entry.getName())) {
					throw new Stopped(NOT_A_BACKUP, backup, "it holds the name " + entry.getName());
				}
				if (isHidden(entry.getName())) {
					continue;
				}
				Matcher save = SAVE.matcher(entry.getName());
				if (within == null && save.matches()) {
					within = save.group(1) != null ? save.group(1) : "";
				}
				long size = 0;
				for (int count = zip.read(piece); count >= 0; count = zip.read(piece)) {
					size += count;
				}
				names.add(entry.getName());
				sizes.add(size);
			}
		} catch (IOException | IllegalArgumentException broken) {
			throw new Stopped(NOT_A_BACKUP, backup, broken);
		}
		if (within == null) {
			throw new Stopped(NOT_A_BACKUP, backup, "there is no save in it");
		}
		int files = 0;
		long total = 0;
		for (int file = 0; file < names.size(); ++file) {
			if (names.get(file).startsWith(within)) {
				++files;
				total += sizes.get(file);
			}
		}
		Progress progress = new Progress(RESTORE, files, total);
		File fresh = new File(folder.getParentFile(), RESTORING);
		ContentFolder.delete(fresh);
		try {
			int file = 0;
			try (ZipInputStream zip = new ZipInputStream(new BufferedInputStream(read(picked, backup)))) {
				for (ZipEntry entry = zip.getNextEntry(); entry != null; entry = zip.getNextEntry()) {
					// The file may have changed since it was read: its names are looked at again.
					if (entry.isDirectory() || !entry.getName().startsWith(within) || !isSafe(entry.getName()) || isHidden(entry.getName())) {
						continue;
					}
					String name = entry.getName().substring(within.length());
					File target = new File(fresh, name);
					makeFolder(target.getParentFile(), name);
					try (OutputStream out = create(target, name)) {
						copy(zip, out, name, ++file, progress);
					}
				}
			} catch (IOException | IllegalArgumentException broken) {
				throw new Stopped(UNREADABLE, backup, broken);
			}
			if (file != files) {
				throw new Stopped(UNREADABLE, backup, "it changed while it was read");
			}
			moveInto(folder, fresh);
		} finally {
			ContentFolder.delete(fresh);
		}
		progress.done(backup);
	}

	/** Every file below fresh, on the same storage as folder, moved to its place in that, over the one there. Each is seen to have a place before any is moved. */
	private static void moveInto(File folder, File fresh) throws Stopped {
		List<File> files = new ArrayList<>();
		collect(fresh, files);
		int under = fresh.getPath().length() + 1;
		for (File file : files) {
			String name = file.getPath().substring(under);
			File target = new File(folder, name);
			makeFolder(target.getParentFile(), name);
			if (target.isDirectory()) {
				throw new Stopped(UNWRITABLE, name, "a folder is in its place");
			}
		}
		for (File file : files) {
			String name = file.getPath().substring(under);
			if (!file.renameTo(new File(folder, name))) {
				throw new Stopped(UNWRITABLE, name, "it cannot be put in its place");
			}
		}
	}

	// ---- Mods

	/** How much of a file is read, by which a zip's unpacking is told: what is in it is not known before. It ends once longest is reached. */
	private static final class Counted extends FilterInputStream {
		private final long longest;
		long count;

		Counted(InputStream in, long longest) {
			super(in);
			this.longest = longest;
		}

		@Override
		public int read() throws IOException {
			int one = count < longest ? super.read() : -1;
			count += one >= 0 ? 1 : 0;
			return one;
		}

		@Override
		public int read(byte[] piece, int from, int most) throws IOException {
			int read = count < longest ? super.read(piece, from, most) : -1;
			count += Math.max(read, 0);
			return read;
		}

		@Override
		public long skip(long most) throws IOException {
			long skipped = super.skip(most);
			count += skipped;
			return skipped;
		}
	}

	/**
	 * The zip picked unpacked into folder, which is emptied first, for the game to add the mod it holds; what is hidden is left
	 * out. A large pack of textures stays where it is instead, and is read there.
	 */
	private void unpack(File folder, Uri picked) throws Stopped {
		String name = nameOf(picked);
		ContentFolder.delete(folder);
		if (link(picked, name)) {
			new Progress(MOD_ZIP, 0, 0).done(name);
			return;
		}
		makeFolder(folder, name);
		int entries = 0;
		int files = 0;
		Progress progress = new Progress(MOD_ZIP, 0, sizeOf(picked));
		Counted read = new Counted(new BufferedInputStream(read(picked, name)), Long.MAX_VALUE);
		try (ZipInputStream zip = new ZipInputStream(read)) {
			byte[] piece = new byte[1 << 16];
			for (ZipEntry entry = zip.getNextEntry(); entry != null; entry = zip.getNextEntry()) {
				++entries;
				if (entry.isDirectory() || isHidden(entry.getName())) {
					continue;
				}
				if (!isSafe(entry.getName())) {
					throw new Stopped(NOT_A_MOD, name, "it holds the name " + entry.getName());
				}
				File target = new File(folder, entry.getName());
				makeFolder(target.getParentFile(), target.getName());
				++files;
				try (OutputStream out = create(target, target.getName())) {
					for (int count = zip.read(piece); count >= 0; count = zip.read(piece)) {
						try {
							out.write(piece, 0, count);
						} catch (IOException failed) {
							throw new Stopped(UNWRITABLE, target.getName(), failed);
						}
						progress.at(target.getName(), files, read.count);
					}
				}
			}
		} catch (IOException | IllegalArgumentException broken) {
			throw new Stopped(entries == 0 ? NOT_A_ZIP : UNREADABLE, name, broken);
		}
		if (entries == 0) {
			throw new Stopped(NOT_A_ZIP, name, "nothing is in it");
		}
		progress.done(name);
	}

	/** Whether a zip is one the game reads where it lies from now on, for which the permission to read it is kept. */
	private boolean link(Uri picked, String name) {
		int file = open(picked.toString());
		if (file < 0) {
			return false;
		}
		try {
			resolver.takePersistableUriPermission(picked, Intent.FLAG_GRANT_READ_URI_PERMISSION);
		} catch (SecurityException refused) {
			// An online storage's, say: it is copied while it may be read.
			closeQuietly(ParcelFileDescriptor.adoptFd(file));
			return false;
		}
		if (NativeGame.linkPack(file, bytes(name), bytes(picked.toString()))) {
			return true;
		}
		forget(picked);
		return false;
	}

	private static void closeQuietly(ParcelFileDescriptor file) {
		try {
			file.close();
		} catch (IOException failed) {
			Log.w(GameActivity.TAG, "A file does not close: " + failed.getMessage());
		}
	}

	/** Everything in the folder picked copied into folder, which is emptied first, for the game to add the mod it holds; what is hidden is left out. */
	private void copyFolder(File folder, Uri picked) throws Stopped {
		String root = DocumentsContract.getTreeDocumentId(picked);
		String name = nameOf(DocumentsContract.buildDocumentUriUsingTree(picked, root));
		tell(MOD_FOLDER, COPYING, 0, name, 0, 0, 0, 0, "");
		ContentFolder.delete(folder);
		makeFolder(folder, name);

		List<DiscFolder.Entry> files = new ArrayList<>();
		List<File> targets = new ArrayList<>();
		long total = 0;
		// Every file is found before any is copied, and how many there are by now told as that of one that is not begun.
		Progress found = new Progress(MOD_FOLDER, 0, 0);
		ArrayDeque<String> folders = new ArrayDeque<>();
		ArrayDeque<File> into = new ArrayDeque<>();
		folders.add(root);
		into.add(folder);
		while (!folders.isEmpty()) {
			List<DiscFolder.Entry> within = new ArrayList<>();
			List<DiscFolder.Entry> further = DiscFolder.list(resolver, picked, folders.remove(), within);
			File there = into.remove();
			if (further == null) {
				throw new Stopped(UNREADABLE, name, "a folder in it cannot be read");
			}
			for (DiscFolder.Entry one : further) {
				folders.add(one.id);
				into.add(new File(there, one.name));
			}
			if (!within.isEmpty()) {
				makeFolder(there, there.getName());
			}
			for (DiscFolder.Entry one : within) {
				files.add(one);
				targets.add(new File(there, one.name));
				total += Math.max(one.size, 0);
			}
			found.at(name, files.size(), 0);
		}

		Progress progress = new Progress(MOD_FOLDER, files.size(), total);
		ExecutorService copiers = Executors.newFixedThreadPool(COPIERS, work -> new Thread(work, "FileTransfers"));
		List<Future<Void>> copies = new ArrayList<>();
		for (int file = 0; file < files.size(); ++file) {
			int number = file;
			copies.add(copiers.submit(() -> {
				DiscFolder.Entry one = files.get(number);
				if (!progress.stopped) {
					try (InputStream in = read(DocumentsContract.buildDocumentUriUsingTree(picked, one.id), one.name); OutputStream out = create(targets.get(number), one.name)) {
						copy(in, out, one.name, number + 1, progress);
					} catch (IOException failed) {
						throw new Stopped(UNWRITABLE, one.name, failed);
					}
				}
				return null;
			}));
		}
		copiers.shutdown();
		Stopped first = null;
		for (int file = 0; file < copies.size(); ++file) {
			try {
				copies.get(file).get();
			} catch (ExecutionException failed) {
				// The others stop at their next piece; each is waited for all the same.
				progress.stopped = true;
				if (first == null) {
					first = failed.getCause() instanceof Stopped ? (Stopped) failed.getCause() : new Stopped(UNREADABLE, files.get(file).name, failed);
				}
			} catch (InterruptedException never) {
				Thread.currentThread().interrupt();
			}
		}
		if (first != null) {
			throw first;
		}
		progress.done(name);
	}

	// ---- What all of them do

	/** Copies all there is in in, a failure told of as that of the side it was on. */
	private static void copy(InputStream in, OutputStream out, String name, int file, Progress progress) throws Stopped {
		byte[] piece = new byte[1 << 18];
		while (!progress.stopped) {
			int count;
			try {
				count = in.read(piece);
			} catch (IOException failed) {
				throw new Stopped(UNREADABLE, name, failed);
			}
			if (count < 0) {
				return;
			}
			try {
				out.write(piece, 0, count);
			} catch (IOException failed) {
				throw new Stopped(UNWRITABLE, name, failed);
			}
			progress.copied(name, file, count);
		}
	}

	/** Makes target of all there is in in: under a hidden name first, so that no half of a file ever stands there. */
	private static void put(InputStream in, File target, String name, int file, Progress progress) throws Stopped {
		File part = new File(target.getParentFile(), "." + target.getName() + ".part");
		try {
			try (OutputStream out = create(part, name)) {
				copy(in, out, name, file, progress);
			} catch (IOException failed) {
				throw new Stopped(UNWRITABLE, name, failed);
			}
			if (!part.renameTo(target)) {
				throw new Stopped(UNWRITABLE, name, "it cannot be put in its place");
			}
		} finally {
			ContentFolder.delete(part);
		}
	}

	/** Writes a file of the app's into the one the player named. Opening that ends what it held, so everything else is seen to before. */
	private void write(File whole, Uri picked, String name, Progress progress) throws Stopped {
		try (InputStream in = read(whole, name)) {
			if (!hasRoom(picked, whole.length())) {
				throw new Stopped(NO_ROOM, name, "there is no room for " + whole.length() + " bytes");
			}
			try (OutputStream out = truncated(picked)) {
				copy(in, out, name, 1, progress);
			}
		} catch (IOException | RuntimeException failed) {
			throw new Stopped(UNWRITABLE, name, failed);
		}
	}

	/** Whether a file's storage has room for so many bytes in the place of what that holds; taken for so where it does not tell. */
	private boolean hasRoom(Uri picked, long bytes) {
		try (ParcelFileDescriptor file = resolver.openFileDescriptor(picked, "r")) {
			if (file == null || file.getStatSize() < 0) {
				return true;
			}
			StructStatVfs storage = Os.fstatvfs(file.getFileDescriptor());
			return storage.f_bavail * storage.f_frsize + file.getStatSize() >= bytes;
		} catch (IOException | ErrnoException | RuntimeException unknown) {
			Log.w(GameActivity.TAG, "A storage does not tell its room: " + unknown.getMessage());
			return true;
		}
	}

	/** The file emptied: what it held before may have been longer. */
	private OutputStream truncated(Uri picked) throws IOException {
		OutputStream out;
		try {
			out = resolver.openOutputStream(picked, "wt");
		} catch (FileNotFoundException | RuntimeException unknown) {
			// Not every storage knows how.
			out = resolver.openOutputStream(picked, "w");
		}
		if (out == null) {
			throw new IOException("nothing takes it");
		}
		return out;
	}

	private void discard(Uri picked) {
		try {
			DocumentsContract.deleteDocument(resolver, picked);
		} catch (FileNotFoundException | RuntimeException failed) {
			Log.w(GameActivity.TAG, "An empty file stays: " + failed.getMessage());
		}
	}

	private InputStream read(Uri picked, String name) throws Stopped {
		try {
			InputStream in = resolver.openInputStream(picked);
			if (in == null) {
				throw new Stopped(UNREADABLE, name, "nothing is there");
			}
			return in;
		} catch (IOException | RuntimeException failed) {
			throw new Stopped(UNREADABLE, name, failed);
		}
	}

	private static InputStream read(File file, String name) throws Stopped {
		try {
			return new FileInputStream(file);
		} catch (IOException failed) {
			throw new Stopped(UNREADABLE, name, failed);
		}
	}

	private static OutputStream create(File file, String name) throws Stopped {
		try {
			return new FileOutputStream(file);
		} catch (IOException failed) {
			throw new Stopped(UNWRITABLE, name, failed);
		}
	}

	private static void makeFolder(File folder, String name) throws Stopped {
		if (!folder.isDirectory() && !folder.mkdirs() && !folder.isDirectory()) {
			throw new Stopped(UNWRITABLE, name, "no folder can be made at " + folder);
		}
	}

	/** Whether a name in a zip leads to a place in the folder it is unpacked to. */
	private static boolean isSafe(String name) {
		if (name.startsWith("/") || name.indexOf('\\') >= 0) {
			return false;
		}
		for (String part : name.split("/", -1)) {
			if (part.isEmpty() || part.equals(".") || part.equals("..")) {
				return false;
			}
		}
		return true;
	}

	/** Whether any part of it is hidden, a Mac's companion files among them, which the game never reads. */
	private static boolean isHidden(String name) {
		return name.startsWith(".") || name.contains("/.");
	}

	/** What the player knows a file by, fit to be a file's name here. */
	private String nameOf(Uri file) {
		String name = null;
		try (Cursor row = resolver.query(file, new String[] {OpenableColumns.DISPLAY_NAME}, null, null, null)) {
			if (row != null && row.moveToFirst()) {
				name = row.getString(0);
			}
		} catch (RuntimeException failed) {
			Log.w(GameActivity.TAG, "A file does not tell its name: " + failed.getMessage());
		}
		if (name == null) {
			name = file.getLastPathSegment();
		}
		name = name != null ? name.replace('/', '_') : "";
		return name.isEmpty() || name.equals(".") || name.equals("..") ? "file" : name;
	}

	/** A file's length, -1 where its storage does not know it. */
	private long lengthOf(Uri file) {
		try (Cursor row = resolver.query(file, new String[] {OpenableColumns.SIZE}, null, null, null)) {
			return row != null && row.moveToFirst() && !row.isNull(0) ? row.getLong(0) : -1;
		} catch (RuntimeException failed) {
			return -1;
		}
	}

	/** The same for what a transfer copies, of which nothing is told where it is not known. */
	private long sizeOf(Uri file) {
		return Math.max(lengthOf(file), 0);
	}
}

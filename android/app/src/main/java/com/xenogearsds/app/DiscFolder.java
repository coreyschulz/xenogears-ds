package com.xenogearsds.app;

import android.content.ActivityNotFoundException;
import android.content.ContentResolver;
import android.content.Context;
import android.content.Intent;
import android.content.SharedPreferences;
import android.content.UriPermission;
import android.database.Cursor;
import android.net.Uri;
import android.os.Handler;
import android.os.Looper;
import android.os.ParcelFileDescriptor;
import android.os.SystemClock;
import android.os.storage.StorageManager;
import android.os.storage.StorageVolume;
import android.provider.DocumentsContract;
import android.provider.DocumentsContract.Document;
import android.system.ErrnoException;
import android.system.Os;
import android.system.OsConstants;
import android.util.Log;

import org.json.JSONArray;
import org.json.JSONException;
import org.json.JSONObject;

import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.util.ArrayDeque;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.Collections;
import java.util.HashMap;
import java.util.HashSet;
import java.util.Iterator;
import java.util.List;
import java.util.Locale;
import java.util.Map;
import java.util.Set;
import java.util.concurrent.CountDownLatch;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;
import java.util.concurrent.TimeUnit;
import java.util.regex.Matcher;
import java.util.regex.Pattern;

/**
 * The folder the player keeps their discs in, chosen with the system's own picker, which lets the app read there and nowhere else.
 *
 * The game looks through folders by their paths, and has none to this one. So a folder of the app's own stands for it: with an
 * empty file for each disc image there, which the game is given open (NativeGame.giveFile, Foundation/GivenFiles.h), and each
 * sheet that describes images copied whole. The discs themselves are read where they lie; nothing of them is copied.
 */
final class DiscFolder {
	/** How the game hears of it. */
	interface Told {
		/** The folder that stands for the one just chosen; null where the player chose none. */
		void folderChosen(File folder);

		/** The folder that stands for the one chosen before, which was looked through again. */
		void folderRefreshed(File folder);

		/** The device has no picker. */
		void noPicker();
	}

	private static final int REQUEST = 0x4453;

	private static final String[] COLUMNS = {Document.COLUMN_DOCUMENT_ID, Document.COLUMN_DISPLAY_NAME, Document.COLUMN_MIME_TYPE, Document.COLUMN_SIZE,
		Document.COLUMN_LAST_MODIFIED};
	/** What the game reads (Media/GameLibrary.cpp): sheets, images, and the files it knows but does not read, to tell the player of. */
	private static final String SHEET = "cue";
	private static final Set<String> IMAGES = new HashSet<>(Arrays.asList("bin", "iso", "img", "chd", "mdf"));
	private static final Set<String> NAMED = new HashSet<>(Arrays.asList("mds", "pbp", "ecm", "zip", "7z", "rar", "nrg", "cdi"));
	private static final Pattern SHEET_FILE = Pattern.compile("^\\s*FILE\\s+(?:\"([^\"]*)\"|(\\S+))", Pattern.MULTILINE | Pattern.CASE_INSENSITIVE);

	/** After so many folders or images the rest is left, a whole storage's say. A folder that is begun is seen through: in some all lies side by side. */
	private static final int MOST_FOLDERS = 2000;
	private static final int MOST_IMAGES = 2000;
	/** The player is only told of them, and of a few at a time. */
	private static final int MOST_ARCHIVES = 100;
	/** No image of one of the game's discs is as small, packed or not. */
	private static final long SMALLEST_IMAGE = 16 << 20;
	private static final long LONGEST_SHEET = 1 << 20;
	/** How long the game stands still for a look it waits for. */
	private static final long LONGEST_WAIT_SECONDS = 4;
	/** How long what such a look found is taken for what is there. */
	private static final long LOOK_LASTS_MILLISECONDS = 1000;

	/** The provider of the device's own storage and of cards, whose names for folders are "volume:path". */
	private static final String STORAGE = "com.android.externalstorage.documents";

	private static final String KEPT = "discs";
	private static final String TREE = "tree";
	private static final String NAME = "name";
	private static final String PLACE = "place";
	private static final String NUMBER = "number";
	private static final String PLAYED = "played";

	/** A file of the player's. */
	static final class Entry {
		final String id;
		final String name;
		/** In bytes, and the time of its last change; -1 where the storage does not know. */
		final long size;
		final long changed;

		Entry(String id, String name, long size, long changed) {
			this.id = id;
			this.name = name;
			this.size = size;
			this.changed = changed;
		}

		/** Whether it is that file, as it was then: false where that cannot be told. */
		boolean isStill(Entry before) {
			return before != null && id.equals(before.id) && size >= 0 && size == before.size && changed > 0 && changed == before.changed;
		}

		String kind() {
			return name.substring(name.lastIndexOf('.') + 1).toLowerCase(Locale.ROOT);
		}

		/** Whether it may be one of the game's discs, by its name and, where that is known, its size. */
		boolean mayBeDisc() {
			return IMAGES.contains(kind()) && (size < 0 || size >= SMALLEST_IMAGE);
		}
	}

	/** What a look through the player's folder found by now. */
	private static final class Look {
		/** The sheets, and the images the game was given, by their paths in the folder. */
		final Map<String, Entry> files = new HashMap<>();
		/** The app's files that stand for the player's. */
		final Set<File> there = new HashSet<>();
		int images;
		int archives;
	}

	private final GameActivity game;
	private final Told told;
	private final ContentResolver resolver;
	private final SharedPreferences kept;
	private final File root;
	private final Handler handler = new Handler(Looper.getMainLooper());
	private final ExecutorService worker = Executors.newSingleThreadExecutor(work -> new Thread(work, "DiscFolder"));
	/** Open once the images played from last are given to the game. */
	private final CountDownLatch given = new CountDownLatch(1);
	/** The last look the game waited for, open once that has ended, and when it did. */
	private CountDownLatch awaited;
	private volatile long awaitedEnd;
	/** The player's file each of the app's stands for, of those given or copied since this program's start. This and what follows is the worker's. */
	private final Map<File, Entry> standing = new HashMap<>();
	/** What the last look found. */
	private Map<String, Entry> found = Collections.emptyMap();
	/** It was there and could be read at the last look. */
	private volatile boolean readable = true;
	/** That look left a part of it out. */
	private volatile boolean cutShort;

	DiscFolder(GameActivity game, Told told) {
		this.game = game;
		this.told = told;
		resolver = game.getContentResolver();
		kept = game.getSharedPreferences(KEPT, Context.MODE_PRIVATE);
		root = new File(plain(game.getFilesDir()), "Discs");
	}

	/** A path without links in it, as SDL tells the game of the app's folder. */
	private static File plain(File path) {
		try {
			return path.getCanonicalFile();
		} catch (IOException failed) {
			return path;
		}
	}

	/** The chosen folder's name; null while there is none. */
	String name() {
		return kept.getString(NAME, null);
	}

	/** Whether the last look through it found it at all: it may be on a card that is out, and the player may take back what they allowed. */
	boolean isReadable() {
		return readable;
	}

	/** Whether the last look ended before all of it was looked through, as there was so much. */
	boolean isCutShort() {
		return cutShort;
	}

	/** Whether tree is the folder the discs are in, which is to stay readable. */
	static boolean uses(Context context, Uri tree) {
		return tree.toString().equals(context.getSharedPreferences(KEPT, Context.MODE_PRIVATE).getString(TREE, null));
	}

	private Uri tree() {
		String tree = kept.getString(TREE, null);
		return tree != null ? Uri.parse(tree) : null;
	}

	/** The folder of the app's that stands for the chosen one: it has the path the player knows, which the game's options show (App/DiscFolderChooser.cpp). */
	private File folder() {
		File folder = numbered();
		for (String part : kept.getString(PLACE, "").split("/")) {
			if (!part.replace(".", "").isEmpty()) {
				folder = new File(folder, part);
			}
		}
		return folder.equals(numbered()) ? new File(folder, "Discs") : folder;
	}

	/** The folder that path is in: another for each choice, as the game takes a folder of the same path for the same. */
	private File numbered() {
		return new File(root, Integer.toString(kept.getInt(NUMBER, 0)));
	}

	/** What the game has for a path of that folder: the same file as the player knows it. */
	String playersPath(String path) {
		return path.replace(folder().getPath() + "/", "");
	}

	/** Opens the system's picker, in the folder chosen before. */
	void choose() {
		Intent picker = new Intent(Intent.ACTION_OPEN_DOCUMENT_TREE);
		picker.addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION | Intent.FLAG_GRANT_PERSISTABLE_URI_PERMISSION);
		picker.putExtra(Intent.EXTRA_LOCAL_ONLY, true);
		Uri before = tree();
		if (before != null) {
			picker.putExtra(DocumentsContract.EXTRA_INITIAL_URI, DocumentsContract.buildDocumentUriUsingTree(before, DocumentsContract.getTreeDocumentId(before)));
		}
		try {
			game.startActivityForResult(picker, REQUEST);
		} catch (ActivityNotFoundException none) {
			told.noPicker();
		}
	}

	/** The picker's answer; false where it was another's. */
	boolean answered(int request, Intent answer) {
		if (request != REQUEST) {
			return false;
		}
		Uri tree = answer != null ? answer.getData() : null;
		if (tree == null) {
			told.folderChosen(null);
			return true;
		}
		worker.execute(() -> {
			File folder = done(() -> adopt(tree)) ? folder() : null;
			handler.post(() -> told.folderChosen(folder));
		});
		return true;
	}

	/**
	 * Does what the worker is asked to, and whether that went well: a failure is a line in the log and not the app's end, as the
	 * player may be in the middle of the game. The folders are another app's to tell of, which may answer with anything.
	 */
	private boolean done(Runnable task) {
		try {
			task.run();
			return true;
		} catch (RuntimeException failed) {
			Log.e(GameActivity.TAG, "The disc folder cannot be looked through", failed);
			unreadable();
			return false;
		}
	}

	/** The folder is not to be had. What was opened in it goes with its storage, so it is all opened anew once that is back. */
	private void unreadable() {
		readable = false;
		standing.clear();
	}

	/** Takes a chosen folder for the one the discs are in. */
	private void adopt(Uri tree) {
		Uri before = tree();
		try {
			// Kept until the player chooses another or takes it back in the system's settings.
			resolver.takePersistableUriPermission(tree, Intent.FLAG_GRANT_READ_URI_PERMISSION);
		} catch (SecurityException refused) {
			Log.w(GameActivity.TAG, "The folder can be read only until the app ends: " + refused.getMessage());
		}
		for (UriPermission permission : resolver.getPersistedUriPermissions()) {
			// Files picked are kept too, those of mods (FileTransfers.keepOnly).
			if (permission.getUri().equals(before) && !tree.equals(before) && !SaveFolder.uses(game, before)) {
				resolver.releasePersistableUriPermission(before, Intent.FLAG_GRANT_READ_URI_PERMISSION);
			}
		}
		// The last one's goes with the next start.
		String name = nameOf(tree);
		kept.edit().putString(TREE, tree.toString()).putString(NAME, name).putString(PLACE, placeOf(tree, name)).putInt(NUMBER, kept.getInt(NUMBER, 0) + 1).remove(PLAYED).commit();
		fill();
	}

	/** Looks through the player's folder again, for files that came or went; nothing where they never chose one, their discs being in the app's own. */
	void refresh() {
		if (tree() == null) {
			return;
		}
		worker.execute(() -> {
			done(this::fill);
			File folder = folder();
			handler.post(() -> told.folderRefreshed(folder));
		});
	}

	/**
	 * The same, and waits until it is done, though only so long: what a look that takes longer finds is there the next time. The
	 * game asks for each release its disc may be of by itself, for which one look is enough. On the game's own thread.
	 */
	void refreshNow() {
		boolean ended = awaited != null && awaited.getCount() == 0;
		if (tree() == null || ended && SystemClock.elapsedRealtime() - awaitedEnd < LOOK_LASTS_MILLISECONDS) {
			return;
		}
		if (awaited == null || ended) {
			CountDownLatch look = new CountDownLatch(1);
			awaited = look;
			worker.execute(() -> {
				done(this::fill);
				awaitedEnd = SystemClock.elapsedRealtime();
				look.countDown();
			});
		}
		try {
			awaited.await(LONGEST_WAIT_SECONDS, TimeUnit.SECONDS);
		} catch (InterruptedException never) {
			Thread.currentThread().interrupt();
		}
	}

	/** Has the images the game played from last given to it, for which its own thread waits before it looks for its discs (awaitGiven). */
	void giveAgain() {
		worker.execute(() -> {
			done(this::giveLast);
			given.countDown();
		});
	}

	/** Waits until they are given. Never on the main thread. */
	void awaitGiven() {
		try {
			given.await();
		} catch (InterruptedException never) {
			Thread.currentThread().interrupt();
		}
	}

	/** The files the game found its discs in: those of the folder's are given first of all at the next start. From any thread. */
	void keepPlayed(String... files) {
		if (tree() == null) {
			return;
		}
		worker.execute(() -> done(() -> {
			String within = folder().getPath() + "/";
			Map<String, Object> played = new HashMap<>();
			for (String file : files) {
				String path = file.startsWith(within) ? file.substring(within.length()) : "";
				Entry entry = found.get(path);
				if (entry != null) {
					played.put(path, Arrays.asList(entry.id, entry.size, entry.changed));
				}
			}
			kept.edit().putString(PLAYED, new JSONObject(played).toString()).apply();
		}));
	}

	/**
	 * Makes the app's folder hold what the game played from last and nothing else, each image opened anew, as what is open does
	 * not outlive a program. The others, which may be a whole collection, come with the look after the game's start. One that is
	 * not to be had, on a card that is not in say, has no file either.
	 */
	private void giveLast() {
		File[] folders = root.listFiles();
		if (folders != null) {
			for (File folder : folders) {
				if (!folder.equals(numbered())) {
					ContentFolder.delete(folder);
				}
			}
		}
		Uri tree = tree();
		if (tree == null) {
			return;
		}
		Map<String, Entry> played = played();
		if (played == null) {
			// It never played from this folder: any image there may be the game's.
			fill();
			return;
		}
		Set<File> there = new HashSet<>();
		for (Map.Entry<String, Entry> one : played.entrySet()) {
			File file = new File(folder(), one.getKey());
			if (one.getValue().kind().equals(SHEET) ? file.isFile() : give(tree, one.getValue(), file)) {
				standing.put(file, one.getValue());
				there.add(file);
			}
		}
		leaveOnly(folder(), there);
		found = played;
	}

	/** Makes the app's folder stand for the player's as that is now; where that cannot be read, what is known of it stays. */
	private void fill() {
		Uri tree = tree();
		File folder = folder();
		Look look = new Look();
		ArrayDeque<String[]> folders = new ArrayDeque<>();
		try {
			folders.add(new String[] {DocumentsContract.getTreeDocumentId(tree), ""});
			for (int count = 0; !folders.isEmpty() && count < MOST_FOLDERS && look.images < MOST_IMAGES; ++count) {
				String[] next = folders.remove();
				List<Entry> files = new ArrayList<>();
				List<Entry> further = list(resolver, tree, next[0], files);
				if (further == null && count == 0) {
					unreadable();
					return;
				}
				for (Entry within : further != null ? further : Collections.<Entry>emptyList()) {
					folders.add(new String[] {within.id, next[1] + within.name + "/"});
				}
				standFor(tree, files, new File(folder, next[1]), next[1], look);
			}
		} catch (SecurityException refused) {
			Log.w(GameActivity.TAG, "The disc folder may not be read any more: " + refused.getMessage());
			unreadable();
			return;
		}
		readable = true;
		cutShort = !folders.isEmpty();
		leaveOnly(folder, look.there);
		standing.keySet().retainAll(look.there);
		found = look.files;
		Log.i(GameActivity.TAG, look.images + " disc images are in the folder chosen");
		if (cutShort) {
			Log.w(GameActivity.TAG, "Only a part of that folder was looked through: " + folders.size() + " of the folders in it were left out, with all they hold");
		}
	}

	/** The folders in one of the player's, null where it cannot be looked through; the files in it go to files. */
	static List<Entry> list(ContentResolver resolver, Uri tree, String id, List<Entry> files) {
		List<Entry> folders = new ArrayList<>();
		try (Cursor within = resolver.query(DocumentsContract.buildChildDocumentsUriUsingTree(tree, id), COLUMNS, null, null, null)) {
			if (within == null) {
				return null;
			}
			while (within.moveToNext()) {
				String name = within.getString(1);
				// What is hidden is so from the game too, and no name leads out of a folder.
				if (name == null || name.isEmpty() || name.startsWith(".") || name.indexOf('/') >= 0) {
					continue;
				}
				Entry entry = new Entry(within.getString(0), name, within.isNull(3) ? -1 : within.getLong(3), within.isNull(4) ? -1 : within.getLong(4));
				(Document.MIME_TYPE_DIR.equals(within.getString(2)) ? folders : files).add(entry);
			}
		} catch (IllegalArgumentException | IllegalStateException gone) {
			Log.w(GameActivity.TAG, "A folder cannot be looked through: " + gone.getMessage());
			return null;
		}
		return folders;
	}

	/** Makes folder's files for those of one of the player's folders; under is its path in the chosen one. */
	private void standFor(Uri tree, List<Entry> files, File folder, String under, Look look) {
		// Sheets first. One may write its files' names in other cases than they have, which the player's storage takes for the same and the app's does not.
		files.sort((one, other) -> Boolean.compare(!one.kind().equals(SHEET), !other.kind().equals(SHEET)));
		Map<String, String> named = new HashMap<>();
		for (Entry entry : files) {
			String kind = entry.kind();
			if (kind.equals(SHEET)) {
				File sheet = new File(folder, entry.name);
				String text = entry.size <= LONGEST_SHEET && makeFolder(folder) ? copySheet(tree, entry, sheet) : null;
				if (text != null) {
					look.there.add(sheet);
					look.files.put(under + entry.name, entry);
					for (Matcher file = SHEET_FILE.matcher(text); file.find();) {
						String name = file.group(1) != null ? file.group(1) : file.group(2);
						named.putIfAbsent(name.toLowerCase(Locale.ROOT), name);
					}
				}
				continue;
			}
			String asWritten = named.get(entry.name.toLowerCase(Locale.ROOT));
			String name = asWritten != null ? asWritten : entry.name;
			File file = new File(folder, name);
			if (entry.mayBeDisc()) {
				if (give(tree, entry, file)) {
					look.there.add(file);
					look.files.put(under + name, entry);
					++look.images;
				}
				continue;
			}
			// Files that only have to be there: a sheet's smaller ones, another game's music say, which the game would miss, and those it tells the player of.
			boolean missed = IMAGES.contains(kind) ? asWritten != null : NAMED.contains(kind) && ++look.archives <= MOST_ARCHIVES;
			if (missed && makeFolder(folder) && makeEmpty(file)) {
				look.there.add(file);
			}
		}
	}

	/** Copies a sheet, unless the copy there is still right, and returns its text; null where it cannot be read. */
	private String copySheet(Uri tree, Entry entry, File sheet) {
		// The game may be reading the one from before.
		File fresh = new File(sheet.getParentFile(), "." + sheet.getName());
		try {
			if (!entry.isStill(standing.get(sheet)) || !sheet.isFile()) {
				try (InputStream in = resolver.openInputStream(DocumentsContract.buildDocumentUriUsingTree(tree, entry.id)); OutputStream out = new FileOutputStream(fresh)) {
					byte[] piece = new byte[1 << 14];
					long copied = 0;
					for (int count = in != null ? in.read(piece) : -1; count > 0 && copied <= LONGEST_SHEET; count = in.read(piece)) {
						out.write(piece, 0, count);
						copied += count;
					}
				}
				if (!fresh.renameTo(sheet)) {
					throw new IOException("it cannot be put in its place");
				}
				standing.put(sheet, entry);
			}
			return new String(Files.readAllBytes(sheet.toPath()), StandardCharsets.UTF_8);
		} catch (IOException | SecurityException | IllegalArgumentException failed) {
			Log.w(GameActivity.TAG, "A sheet cannot be read: " + failed.getMessage());
			ContentFolder.delete(fresh);
			return null;
		}
	}

	/** Opens an image for the game, unless it has it still, with an empty file to stand for it; where it cannot be opened, neither is there. */
	private boolean give(Uri tree, Entry image, File file) {
		if (image.isStill(standing.get(file))) {
			return makeFolder(file.getParentFile()) && makeEmpty(file);
		}
		try (ParcelFileDescriptor open = resolver.openFileDescriptor(DocumentsContract.buildDocumentUriUsingTree(tree, image.id), "r")) {
			if (open == null) {
				throw new IOException("nothing is there");
			}
			// Discs are read out of order, which what comes through a pipe is not to be.
			Os.lseek(open.getFileDescriptor(), 0, OsConstants.SEEK_END);
			if (!makeFolder(file.getParentFile()) || !makeEmpty(file)) {
				return false;
			}
			NativeGame.giveFile(file.getPath().getBytes(StandardCharsets.UTF_8), open.detachFd());
			standing.put(file, image);
			return true;
		} catch (IOException | ErrnoException | SecurityException | IllegalArgumentException | IllegalStateException failed) {
			Log.w(GameActivity.TAG, "A disc image cannot be opened: " + failed.getMessage());
			if (file.exists() && !file.delete()) {
				Log.w(GameActivity.TAG, "Its file cannot be deleted");
			}
			return false;
		}
	}

	private static boolean makeFolder(File folder) {
		return folder.isDirectory() || folder.mkdirs();
	}

	private static boolean makeEmpty(File file) {
		try {
			return file.exists() || file.createNewFile();
		} catch (IOException failed) {
			Log.w(GameActivity.TAG, "No file can be made: " + failed.getMessage());
			return false;
		}
	}

	/** Deletes from folder what is not there in the player's any more. */
	private static void leaveOnly(File folder, Set<File> there) {
		File[] within = folder.listFiles();
		for (File file : within != null ? within : new File[0]) {
			if (file.isDirectory()) {
				leaveOnly(file, there);
			} else if (!there.contains(file)) {
				ContentFolder.delete(file);
			}
		}
	}

	String nameOf(Uri tree) {
		String id = DocumentsContract.getTreeDocumentId(tree);
		try (Cursor row = resolver.query(DocumentsContract.buildDocumentUriUsingTree(tree, id), new String[] {Document.COLUMN_DISPLAY_NAME}, null, null, null)) {
			if (row != null && row.moveToFirst() && row.getString(0) != null) {
				return row.getString(0);
			}
		} catch (IllegalArgumentException | IllegalStateException | SecurityException failed) {
			Log.w(GameActivity.TAG, "The folder does not tell its name: " + failed.getMessage());
		}
		return id;
	}

	/** Where the player finds the folder of that name: the storage it is on, as the system calls it, and its path there. */
	String placeOf(Uri tree, String name) {
		String[] id = DocumentsContract.getTreeDocumentId(tree).split(":", 2);
		if (STORAGE.equals(tree.getAuthority()) && id.length == 2) {
			for (StorageVolume volume : game.getSystemService(StorageManager.class).getStorageVolumes()) {
				if (id[0].equals(volume.isPrimary() ? "primary" : volume.getUuid())) {
					return volume.getDescription(game).replace('/', ' ') + "/" + id[1];
				}
			}
		}
		return name.replace('/', '_');
	}

	/** The files of the folder's the game found its discs in last, by their paths there; null where it never looked. */
	private Map<String, Entry> played() {
		String last = kept.getString(PLAYED, null);
		if (last == null) {
			return null;
		}
		try {
			JSONObject read = new JSONObject(last);
			Map<String, Entry> played = new HashMap<>();
			for (Iterator<String> paths = read.keys(); paths.hasNext();) {
				String path = paths.next();
				JSONArray file = read.getJSONArray(path);
				played.put(path, new Entry(file.getString(0), new File(path).getName(), file.getLong(1), file.getLong(2)));
			}
			return played;
		} catch (JSONException broken) {
			return null;
		}
	}
}

package com.xenogearsds.app;

import android.content.ActivityNotFoundException;
import android.content.ContentResolver;
import android.content.Context;
import android.content.Intent;
import android.content.SharedPreferences;
import android.content.UriPermission;
import android.database.Cursor;
import android.net.Uri;
import android.provider.DocumentsContract;
import android.provider.DocumentsContract.Document;
import android.util.Log;

import java.io.ByteArrayOutputStream;
import java.io.FileNotFoundException;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.util.ArrayList;
import java.util.HashMap;
import java.util.List;
import java.util.Map;
import java.util.regex.Pattern;

/**
 * The folder the player has their saves kept in step with, chosen with the system's own picker: one that a program of theirs
 * shares with their other devices, say. What goes to it and what comes from it the game decides (Host/SaveFolder.h); here its
 * files are only listed, read, written and removed, by their paths in it. The game does that on a thread of its own.
 */
final class SaveFolder {
	private static final int REQUEST = 0x5346;

	private static final int READ_AND_WRITE = Intent.FLAG_GRANT_READ_URI_PERMISSION | Intent.FLAG_GRANT_WRITE_URI_PERMISSION;

	/** The folders in it that are looked into: nothing else there is the game's, however much there is. */
	private static final String JAPAN = "Japan";
	private static final Pattern CARD = Pattern.compile("Card[1-8]");

	/** No save is as long. */
	private static final int LONGEST = 1 << 20;

	private static final String KEPT = "saves";
	private static final String TREE = "tree";
	private static final String PLACE = "place";

	private final GameActivity game;
	private final ContentResolver resolver;
	private final SharedPreferences kept;
	/** The documents of the folder's files and of the folders they are in, by their paths, as it was last listed. */
	private final Map<String, String> files = new HashMap<>();
	private final Map<String, String> folders = new HashMap<>();

	SaveFolder(GameActivity game) {
		this.game = game;
		resolver = game.getContentResolver();
		kept = game.getSharedPreferences(KEPT, Context.MODE_PRIVATE);
	}

	/** Whether tree is that folder, whose permission is not to be given back then. */
	static boolean uses(Context context, Uri tree) {
		return tree.toString().equals(context.getSharedPreferences(KEPT, Context.MODE_PRIVATE).getString(TREE, null));
	}

	private Uri tree() {
		String tree = kept.getString(TREE, null);
		return tree != null ? Uri.parse(tree) : null;
	}

	/** What tells it from any other, and in the next line where the player finds it; empty while none is chosen. */
	String describe() {
		String tree = kept.getString(TREE, null);
		return tree != null ? tree + "\n" + kept.getString(PLACE, "") : "";
	}

	/** Opens the system's picker, in the folder chosen before; false where the device has none. */
	boolean choose() {
		Intent picker = new Intent(Intent.ACTION_OPEN_DOCUMENT_TREE);
		picker.addFlags(READ_AND_WRITE | Intent.FLAG_GRANT_PERSISTABLE_URI_PERMISSION);
		Uri before = tree();
		if (before != null) {
			picker.putExtra(DocumentsContract.EXTRA_INITIAL_URI, DocumentsContract.buildDocumentUriUsingTree(before, DocumentsContract.getTreeDocumentId(before)));
		}
		try {
			game.startActivityForResult(picker, REQUEST);
			return true;
		} catch (ActivityNotFoundException none) {
			return false;
		}
	}

	/**
	 * The picker's answer; false where it was another's. The folder is kept at once: the system may have ended the program that
	 * asked, and the game of this one is not there yet, but finds it as it starts. Told runs when all is done, on any thread.
	 */
	boolean answered(int request, Intent answer, DiscFolder discs, Runnable told) {
		if (request != REQUEST) {
			return false;
		}
		Uri tree = answer != null ? answer.getData() : null;
		new Thread(() -> {
			if (tree != null) {
				try {
					adopt(tree, discs.placeOf(tree, discs.nameOf(tree)));
				} catch (RuntimeException failed) {
					Log.e(GameActivity.TAG, "The save folder cannot be taken", failed);
				}
			}
			told.run();
		}, "SaveFolder").start();
		return true;
	}

	private synchronized void adopt(Uri tree, String place) {
		Uri before = tree();
		try {
			resolver.takePersistableUriPermission(tree, READ_AND_WRITE);
		} catch (SecurityException refused) {
			Log.w(GameActivity.TAG, "The save folder can be used only until the app ends: " + refused.getMessage());
		}
		kept.edit().putString(TREE, tree.toString()).putString(PLACE, place).commit();
		files.clear();
		folders.clear();
		if (before != null && !before.equals(tree)) {
			giveBack(before);
		}
	}

	/** It is the player's alone again. */
	synchronized void forget() {
		Uri before = tree();
		kept.edit().clear().commit();
		files.clear();
		folders.clear();
		if (before != null) {
			giveBack(before);
		}
	}

	private void giveBack(Uri tree) {
		for (UriPermission permission : resolver.getPersistedUriPermissions()) {
			if (permission.getUri().equals(tree)) {
				// The discs may lie in the same folder, and are still read.
				boolean read = permission.isReadPermission() && !DiscFolder.uses(game, tree);
				int flags = (read ? Intent.FLAG_GRANT_READ_URI_PERMISSION : 0) | (permission.isWritePermission() ? Intent.FLAG_GRANT_WRITE_URI_PERMISSION : 0);
				if (flags != 0) {
					resolver.releasePersistableUriPermission(tree, flags);
				}
			}
		}
	}

	// ---- Its files

	/** The paths of the files in the folders for the cards, one in a line; null where it cannot be looked through. */
	synchronized String list() {
		files.clear();
		folders.clear();
		Uri tree = tree();
		if (tree == null) {
			return null;
		}
		try {
			String root = DocumentsContract.getTreeDocumentId(tree);
			// Some storages list a folder that is gone as an empty one.
			if (!isFolder(DocumentsContract.buildDocumentUriUsingTree(tree, root))) {
				return null;
			}
			folders.put("", root);
			return look(tree, "", true) ? String.join("\n", files.keySet()) : null;
		} catch (RuntimeException failed) {
			Log.w(GameActivity.TAG, "The save folder cannot be looked through: " + failed);
			return null;
		}
	}

	/** Lists the cards' files below one of the folders; false where one cannot be read, which is not to pass for an empty one. */
	private boolean look(Uri tree, String under, boolean first) {
		List<DiscFolder.Entry> within = DiscFolder.list(resolver, tree, folders.get(under), new ArrayList<>());
		if (within == null) {
			return false;
		}
		for (DiscFolder.Entry folder : within) {
			String path = under + folder.name;
			if (first && folder.name.equals(JAPAN)) {
				folders.put(path + "/", folder.id);
				if (!look(tree, path + "/", false)) {
					return false;
				}
			} else if (CARD.matcher(folder.name).matches()) {
				folders.put(path + "/", folder.id);
				List<DiscFolder.Entry> saves = new ArrayList<>();
				if (DiscFolder.list(resolver, tree, folder.id, saves) == null) {
					return false;
				}
				for (DiscFolder.Entry save : saves) {
					files.put(path + "/" + save.name, save.id);
				}
			}
		}
		return true;
	}

	private boolean isFolder(Uri document) {
		try (Cursor one = resolver.query(document, new String[] {Document.COLUMN_MIME_TYPE}, null, null, null)) {
			return one != null && one.moveToFirst() && Document.MIME_TYPE_DIR.equals(one.getString(0));
		}
	}

	/** What a file listed holds; null where it cannot be read. */
	synchronized byte[] read(String path) {
		Uri tree = tree();
		String id = files.get(path);
		if (tree == null || id == null) {
			return null;
		}
		try (InputStream in = resolver.openInputStream(DocumentsContract.buildDocumentUriUsingTree(tree, id))) {
			if (in == null) {
				return null;
			}
			ByteArrayOutputStream bytes = new ByteArrayOutputStream();
			byte[] piece = new byte[1 << 14];
			for (int count = in.read(piece); count >= 0 && bytes.size() <= LONGEST; count = in.read(piece)) {
				bytes.write(piece, 0, count);
			}
			return bytes.toByteArray();
		} catch (IOException | RuntimeException failed) {
			Log.w(GameActivity.TAG, path + " in the save folder cannot be read: " + failed);
			return null;
		}
	}

	/** Writes a file over the one listed, or a new one, and whether that went well. */
	synchronized boolean write(String path, byte[] bytes) {
		Uri tree = tree();
		if (tree == null) {
			return false;
		}
		try {
			String id = files.get(path);
			if (id == null) {
				id = make(tree, folder(tree, path.substring(0, path.lastIndexOf('/') + 1)), "application/octet-stream", path.substring(path.lastIndexOf('/') + 1));
				files.put(path, id);
			}
			try (OutputStream out = emptied(DocumentsContract.buildDocumentUriUsingTree(tree, id))) {
				out.write(bytes);
			}
			return true;
		} catch (IOException | RuntimeException failed) {
			Log.w(GameActivity.TAG, path + " in the save folder cannot be written: " + failed);
			return false;
		}
	}

	/** The folder of that path, which ends in a slash, made where it is not there. */
	private String folder(Uri tree, String path) throws IOException {
		String id = folders.get(path);
		if (id == null) {
			int above = path.lastIndexOf('/', path.length() - 2) + 1;
			if (path.isEmpty()) {
				throw new IOException("the folder was not looked through");
			}
			id = make(tree, folder(tree, path.substring(0, above)), Document.MIME_TYPE_DIR, path.substring(above, path.length() - 1));
			folders.put(path, id);
		}
		return id;
	}

	private String make(Uri tree, String folder, String type, String name) throws IOException {
		Uri made = DocumentsContract.createDocument(resolver, DocumentsContract.buildDocumentUriUsingTree(tree, folder), type, name);
		if (made == null) {
			throw new IOException("nothing was made");
		}
		// Where one of that name has come meanwhile, the system gives this another: the next look finds the one that came.
		try (Cursor one = resolver.query(made, new String[] {Document.COLUMN_DISPLAY_NAME}, null, null, null)) {
			if (one != null && one.moveToFirst() && name.equals(one.getString(0))) {
				return DocumentsContract.getDocumentId(made);
			}
		}
		DocumentsContract.deleteDocument(resolver, made);
		throw new IOException("there is another " + name + " by now");
	}

	/** The file emptied: what it held before may have been longer. */
	private OutputStream emptied(Uri file) throws IOException {
		OutputStream out;
		try {
			out = resolver.openOutputStream(file, "wt");
		} catch (FileNotFoundException | RuntimeException unknown) {
			// Not every storage knows how.
			out = resolver.openOutputStream(file, "w");
		}
		if (out == null) {
			throw new IOException("nothing takes it");
		}
		return out;
	}

	/** Removes a file listed, and whether that went well. */
	synchronized boolean remove(String path) {
		Uri tree = tree();
		String id = files.get(path);
		if (tree == null || id == null) {
			return false;
		}
		try {
			if (!DocumentsContract.deleteDocument(resolver, DocumentsContract.buildDocumentUriUsingTree(tree, id))) {
				return false;
			}
			files.remove(path);
			return true;
		} catch (FileNotFoundException | RuntimeException failed) {
			Log.w(GameActivity.TAG, path + " in the save folder cannot be removed: " + failed);
			return false;
		}
	}
}

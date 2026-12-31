package com.xenogearsds.app;

import android.os.SystemClock;
import android.util.Log;

import java.io.ByteArrayOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.net.HttpURLConnection;
import java.net.URL;
import java.nio.charset.StandardCharsets;

/** A page of the web, asked for with what the system has for it: its proxies and certificates. The game asks for one only for what its player turned on. */
final class WebFetch {
	/** The longest page taken, as on the other systems (Kit/WebFetch.h). */
	private static final int MOST_BYTES = 4 * 1024 * 1024;

	private WebFetch() {}

	/** The page at address, waited for so many seconds at most: its status in the first two bytes, the higher first, then the page; null where no answer came. */
	static byte[] fetch(String address, String agent, byte[] form, int seconds) {
		long end = SystemClock.elapsedRealtime() + seconds * 1000L;
		HttpURLConnection connection = null;
		try {
			connection = (HttpURLConnection) new URL(address).openConnection();
			connection.setConnectTimeout(seconds * 1000);
			connection.setReadTimeout(seconds * 1000);
			connection.setRequestProperty("User-Agent", agent);
			if (form.length > 0) {
				connection.setDoOutput(true);
				connection.setFixedLengthStreamingMode(form.length);
				connection.setRequestProperty("Content-Type", "application/x-www-form-urlencoded");
				try (OutputStream out = connection.getOutputStream()) {
					out.write(form);
				}
			}
			int status = connection.getResponseCode();
			ByteArrayOutputStream answer = new ByteArrayOutputStream();
			answer.write(status >> 8);
			answer.write(status);
			try (InputStream page = status >= 400 ? connection.getErrorStream() : connection.getInputStream()) {
				byte[] piece = new byte[1 << 14];
				for (int count = page != null ? page.read(piece) : -1; count >= 0; count = page.read(piece)) {
					answer.write(piece, 0, count);
					if (answer.size() > MOST_BYTES || SystemClock.elapsedRealtime() > end) {
						return null;
					}
				}
			}
			return answer.toByteArray();
		} catch (IOException | ClassCastException failed) {
			// Without the address, whose fields may name the player.
			Log.w(GameActivity.TAG, "No answer from the web: " + failed.getClass().getSimpleName());
			return null;
		} finally {
			if (connection != null) {
				connection.disconnect();
			}
		}
	}

	static byte[] fetch(byte[] address, byte[] agent, byte[] form, int seconds) {
		return fetch(new String(address, StandardCharsets.UTF_8), new String(agent, StandardCharsets.UTF_8), form, seconds);
	}
}

package io.github.chandandasgit.chaoticfiles;

import android.app.Activity;
import android.content.ClipData;
import android.content.ContentResolver;
import android.content.Context;
import android.content.Intent;
import android.database.Cursor;
import android.net.Uri;
import android.os.Bundle;
import android.provider.MediaStore;
import android.provider.OpenableColumns;
import android.widget.Toast;
import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.util.ArrayList;
import java.util.List;
import org.qtproject.qt.android.bindings.QtActivity;

/** Takes files from Android's Share menu and brings the app to the front, which then asks where they go. */
public final class ShareActivity extends Activity {
    private static final List<String> waiting = new ArrayList<>();

    @Override
    protected void onCreate(Bundle state) {
        super.onCreate(state);
        final ArrayList<Uri> files = filesIn(getIntent());
        if (files.isEmpty()) {
            Toast.makeText(this, "There is no file in what was shared.", Toast.LENGTH_LONG).show();
        } else {
            synchronized (waiting) {
                waiting.clear();
                for (Uri file : files) waiting.add(file.toString());
            }
            final Intent open = new Intent(this, QtActivity.class)
                    .addFlags(Intent.FLAG_ACTIVITY_NEW_TASK | Intent.FLAG_ACTIVITY_CLEAR_TOP | Intent.FLAG_ACTIVITY_SINGLE_TOP
                            | Intent.FLAG_GRANT_READ_URI_PERMISSION);
            // the right to read them ends with this activity, unless it is passed on
            final ClipData clip = ClipData.newRawUri(null, files.get(0));
            for (int i = 1; i < files.size(); ++i) clip.addItem(new ClipData.Item(files.get(i)));
            open.setClipData(clip);
            startActivity(open);
        }
        finish();
    }

    @SuppressWarnings("deprecation")
    private static ArrayList<Uri> filesIn(Intent intent) {
        final ArrayList<Uri> found = new ArrayList<>();
        if (intent == null) return found;
        final ArrayList<Uri> all = new ArrayList<>();
        try {
            if (Intent.ACTION_SEND_MULTIPLE.equals(intent.getAction())) {
                final ArrayList<Uri> several = intent.getParcelableArrayListExtra(Intent.EXTRA_STREAM);
                if (several != null) all.addAll(several);
            } else {
                all.add((Uri) intent.getParcelableExtra(Intent.EXTRA_STREAM));
            }
        } catch (RuntimeException broken) {              // another app can put anything in there
            return found;
        }
        // only what the other app hands over itself: a plain path could name a private file of this app
        for (Uri uri : all)
            if (uri != null && ContentResolver.SCHEME_CONTENT.equals(uri.getScheme())) found.add(uri);
        return found;
    }

    /** What was shared since the last call. */
    static String[] take() {
        synchronized (waiting) {
            final String[] all = waiting.toArray(new String[0]);
            waiting.clear();
            return all;
        }
    }

    /** The file itself if it is one on the phone's storage, or else empty. */
    @SuppressWarnings("deprecation")
    static String path(Context context, String address) {
        final Uri uri = Uri.parse(address);
        if (!MediaStore.AUTHORITY.equals(uri.getAuthority())) return "";
        final String path = column(context, uri, MediaStore.MediaColumns.DATA);
        return path.startsWith("/storage/") && !path.contains("/../") && new File(path).canRead() ? path : "";
    }

    static String name(Context context, String address) {
        return column(context, Uri.parse(address), OpenableColumns.DISPLAY_NAME);
    }

    private static String column(Context context, Uri uri, String column) {
        try (Cursor row = context.getContentResolver().query(uri, new String[] {column}, null, null, null)) {
            final String text = row != null && row.moveToFirst() ? row.getString(0) : null;
            return text != null ? text : "";
        } catch (RuntimeException problem) {
            return "";
        }
    }

    /** Copies the content piece by piece: open, then more() until it returns 0 or, if it failed, less. */
    static final class Copy {
        private final byte[] buffer = new byte[256 * 1024];
        private InputStream in;
        private OutputStream out;

        Copy(Context context, String address, String target) {
            try {
                in = context.getContentResolver().openInputStream(Uri.parse(address));
                if (in != null) out = new FileOutputStream(target);
            } catch (IOException | RuntimeException problem) {
                close();
            }
        }

        int more() {
            if (in == null || out == null) return -1;
            try {
                final int count = in.read(buffer);
                if (count <= 0) return 0;
                out.write(buffer, 0, count);
                return count;
            } catch (IOException | RuntimeException problem) {
                return -1;
            }
        }

        boolean close() {
            boolean fine = true;
            try {
                if (in != null) in.close();
            } catch (IOException problem) {
                // everything was read by then
            }
            try {
                if (out != null) out.close();
            } catch (IOException problem) {
                fine = false;
            }
            in = null;
            out = null;
            return fine;
        }
    }
}

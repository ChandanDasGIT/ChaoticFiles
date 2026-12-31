package io.github.chandandasgit.chaoticfiles;

import android.content.ActivityNotFoundException;
import android.content.Context;
import android.content.Intent;
import android.net.Uri;
import android.webkit.MimeTypeMap;
import androidx.core.content.FileProvider;
import java.io.File;
import java.util.Locale;

/** Opens a file in another app. */
final class FileOpener {
    private FileOpener() {}

    /** False if no app opens it. */
    static boolean open(Context context, String path, boolean choose) {
        try {
            final Uri uri = FileProvider.getUriForFile(context, context.getPackageName() + ".qtprovider", new File(path));
            final int dot = path.lastIndexOf('.');
            final String extension = dot > path.lastIndexOf('/') ? path.substring(dot + 1).toLowerCase(Locale.ROOT) : "";
            final String known = MimeTypeMap.getSingleton().getMimeTypeFromExtension(extension);
            // changes to a copy from a server would be lost, so it can only be read
            final boolean copy = path.startsWith(context.getCacheDir().getPath());
            final Intent intent = new Intent(Intent.ACTION_VIEW)
                    .setDataAndType(uri, known != null ? known : "*/*")
                    .addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION | (copy ? 0 : Intent.FLAG_GRANT_WRITE_URI_PERMISSION));
            context.startActivity(choose ? Intent.createChooser(intent, null) : intent);
            return true;
        } catch (ActivityNotFoundException | IllegalArgumentException | SecurityException problem) {
            return false;
        }
    }
}

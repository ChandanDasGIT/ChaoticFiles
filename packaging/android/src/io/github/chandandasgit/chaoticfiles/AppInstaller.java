package io.github.chandandasgit.chaoticfiles;

import android.content.Context;
import android.content.Intent;
import android.net.Uri;
import android.provider.Settings;
import androidx.core.content.FileProvider;
import java.io.File;

/** Installs a new version of this app. */
final class AppInstaller {
    private AppInstaller() {}

    /** "" if there is none right now. */
    static String apkFolder(Context context) {
        final File cache = context.getExternalCacheDir();
        return cache == null ? "" : new File(cache, "update").getPath();
    }

    static boolean canInstall(Context context) {
        return context.getPackageManager().canRequestPackageInstalls();
    }

    /** Android's "Install unknown apps" page, for this app. */
    static boolean openInstallSettings(Context context) {
        try {
            context.startActivity(new Intent(Settings.ACTION_MANAGE_UNKNOWN_APP_SOURCES, Uri.parse("package:" + context.getPackageName()))
                    .addFlags(Intent.FLAG_ACTIVITY_NEW_TASK));
            return true;
        } catch (RuntimeException problem) {
            return false;
        }
    }

    static boolean install(Context context, String path) {
        try {
            final Uri uri = FileProvider.getUriForFile(context, context.getPackageName() + ".qtprovider", new File(path));
            context.startActivity(new Intent(Intent.ACTION_VIEW)
                    .setDataAndType(uri, "application/vnd.android.package-archive")
                    .addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION | Intent.FLAG_ACTIVITY_NEW_TASK));
            return true;
        } catch (RuntimeException problem) {
            return false;
        }
    }
}

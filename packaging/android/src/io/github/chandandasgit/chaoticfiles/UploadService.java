package io.github.chandandasgit.chaoticfiles;

import android.Manifest;
import android.app.Activity;
import android.app.Notification;
import android.app.NotificationChannel;
import android.app.NotificationManager;
import android.app.PendingIntent;
import android.app.Service;
import android.content.Context;
import android.content.Intent;
import android.content.pm.PackageManager;
import android.content.pm.ServiceInfo;
import android.os.Build;
import android.os.Handler;
import android.os.IBinder;
import android.os.Looper;
import android.os.PowerManager;
import org.qtproject.qt.android.bindings.QtActivity;

/** The notification that lets uploads go on while the app is not on screen. It sends nothing itself. */
public final class UploadService extends Service {
    private static final String CHANNEL = "uploads";
    private static final int ID = 1;
    private static final Handler main = new Handler(Looper.getMainLooper());

    // all of these belong to the main thread
    private static UploadService running;
    private static boolean wanted;
    private static String title = "";
    private static String text = "";
    private static int percent;
    private PowerManager.WakeLock awake;

    /** Shows it, or changes what it says. */
    static void show(Context context, String newTitle, String newText, int newPercent) {
        main.post(() -> {
            title = newTitle;
            text = newText;
            percent = newPercent;
            if (running != null) {
                running.getSystemService(NotificationManager.class).notify(ID, running.notification());
            } else if (!wanted) {
                wanted = true;
                if (Build.VERSION.SDK_INT >= 33 && context instanceof Activity
                        && context.checkSelfPermission(Manifest.permission.POST_NOTIFICATIONS) != PackageManager.PERMISSION_GRANTED)
                    ((Activity) context).requestPermissions(new String[] {Manifest.permission.POST_NOTIFICATIONS}, ID);
                try {
                    context.startForegroundService(new Intent(context, UploadService.class));
                } catch (IllegalStateException notAllowed) {      // the app is not on screen; it uploads as long as it is let
                    wanted = false;
                }
            }
        });
    }

    static void hide() {
        main.post(() -> {
            wanted = false;
            if (running != null) running.stopSelf();
        });
    }

    @Override
    public int onStartCommand(Intent intent, int flags, int startId) {
        final NotificationChannel channel = new NotificationChannel(CHANNEL, "Uploads", NotificationManager.IMPORTANCE_LOW);
        getSystemService(NotificationManager.class).createNotificationChannel(channel);
        startForeground(ID, notification(), ServiceInfo.FOREGROUND_SERVICE_TYPE_DATA_SYNC);     // promised by starting it, even if it ended already
        if (!wanted) {
            stopSelf();
            return START_NOT_STICKY;
        }
        running = this;
        if (awake == null) {
            awake = getSystemService(PowerManager.class).newWakeLock(PowerManager.PARTIAL_WAKE_LOCK, "ChaoticFiles:upload");
            awake.acquire();
        }
        return START_NOT_STICKY;
    }

    /** Android 15 allows six hours a day. */
    @Override
    public void onTimeout(int startId, int type) {
        stopSelf();
    }

    @Override
    public void onDestroy() {
        if (awake != null) awake.release();
        awake = null;
        if (running == this) running = null;
        super.onDestroy();
    }

    @Override
    public IBinder onBind(Intent intent) {
        return null;
    }

    private Notification notification() {
        final Intent open = new Intent(this, QtActivity.class).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK | Intent.FLAG_ACTIVITY_SINGLE_TOP);
        return new Notification.Builder(this, CHANNEL)
                .setSmallIcon(android.R.drawable.stat_sys_upload)
                .setContentTitle(title)
                .setContentText(text)
                .setProgress(100, percent, false)
                .setOngoing(true)
                .setOnlyAlertOnce(true)
                .setContentIntent(PendingIntent.getActivity(this, 0, open, PendingIntent.FLAG_IMMUTABLE | PendingIntent.FLAG_UPDATE_CURRENT))
                .build();
    }
}

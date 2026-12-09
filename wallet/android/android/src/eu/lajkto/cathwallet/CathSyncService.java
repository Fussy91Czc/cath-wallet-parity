package eu.lajkto.cathwallet;

import android.app.*;
import android.content.*;
import android.content.pm.ServiceInfo;
import android.os.*;
import static eu.lajkto.cathwallet.WalletExtras.*;

/** Keeps the existing Qt and wallet/node event loops alive while explicitly requested. */
public final class CathSyncService extends Service {
    private static final String CHANNEL = "cath_sync";
    private static final String OPT_IN = "keepWalletSyncInBackground";
    private static final String START = "eu.lajkto.cathwallet.START_SYNC";
    private static final String STOP = "eu.lajkto.cathwallet.STOP_SYNC";
    private static final int NOTICE = 7115;
    private static volatile boolean requested;
    private static volatile boolean foreground;
    private static volatile boolean failed;
    private PowerManager.WakeLock lock;

    public static boolean enabled() {
        CathActivity a = activity();
        return a != null && prefs(a).getBoolean(OPT_IN, false);
    }
    private static void signal(String kind) {
        try { event(kind, "", ""); }
        catch (UnsatisfiedLinkError noQtApplication) { /* Stale Quick Settings action after process exit. */ }
    }
    public static boolean running() { return foreground; }
    public static boolean unavailable() { return failed; }
    public static void setEnabled(boolean enabled) {
        CathActivity a = activity();
        if (a == null) return;
        prefs(a).edit().putBoolean(OPT_IN, enabled).apply();
        failed = false;
        if (!enabled) run(false, false);
        else if (!notificationsAllowed()) permission(a);
    }

    /** Starting a new FGS is only attempted from the active activity. */
    public static synchronized void run(boolean needed, boolean mayStart) {
        CathActivity a = activity();
        if (a == null) return;
        if (!needed || !enabled()) {
            if (requested || foreground) {
                requested = false;
                a.stopService(new Intent(a, CathSyncService.class));
            }
            return;
        }
        if (requested || foreground || !mayStart || failed) return;
        try {
            requested = true;
            a.startForegroundService(new Intent(a, CathSyncService.class).setAction(START));
        } catch (RuntimeException ex) {
            requested = false;
            failed = true;
            signal("backgroundSyncChanged");
        }
    }

    @Override public int onStartCommand(Intent intent, int flags, int startId) {
        if (intent != null && STOP.equals(intent.getAction())) {
            prefs(this).edit().putBoolean(OPT_IN, false).apply();
            requested = false;
            stopForeground(STOP_FOREGROUND_REMOVE);
            stopSelf();
            signal("backgroundSyncStopped");
            return START_NOT_STICKY;
        }
        // Never bootstrap a new Qt wallet or a saved authenticated session on restart.
        if (intent == null || !START.equals(intent.getAction())
                || !requested || !prefs(this).getBoolean(OPT_IN, false)) {
            stopSelf();
            return START_NOT_STICKY;
        }
        try {
            NotificationManager manager = getSystemService(NotificationManager.class);
            String title = label(this, "Synchronizace CATH", "CATH synchronization", "CATH-Synchronisierung");
            manager.createNotificationChannel(new NotificationChannel(CHANNEL, title, NotificationManager.IMPORTANCE_LOW));
            PendingIntent open = PendingIntent.getActivity(this, 10,
                    new Intent(this, CathActivity.class).setFlags(Intent.FLAG_ACTIVITY_SINGLE_TOP),
                    PendingIntent.FLAG_IMMUTABLE | PendingIntent.FLAG_UPDATE_CURRENT);
            PendingIntent stop = PendingIntent.getService(this, 12,
                    new Intent(this, CathSyncService.class).setAction(STOP),
                    PendingIntent.FLAG_IMMUTABLE | PendingIntent.FLAG_UPDATE_CURRENT);
            Notification n = new Notification.Builder(this, CHANNEL).setSmallIcon(android.R.drawable.stat_notify_sync)
                    .setContentTitle(title).setContentText(label(this,
                        "Synchronizace CATH běží i při skryté peněžence.",
                        "CATH stays synchronized while the wallet is hidden.",
                        "CATH synchronisiert auch bei ausgeblendeter Wallet."))
                    .setContentIntent(open).setOngoing(true).setOnlyAlertOnce(true)
                    .setVisibility(Notification.VISIBILITY_PRIVATE)
                    .addAction(new Notification.Action.Builder(null, label(this,"Zastavit","Stop","Anhalten"), stop).build())
                    .build();
            if (Build.VERSION.SDK_INT >= 29)
                startForeground(NOTICE, n, ServiceInfo.FOREGROUND_SERVICE_TYPE_DATA_SYNC);
            else startForeground(NOTICE, n);
            if (lock == null) {
                lock = getSystemService(PowerManager.class).newWakeLock(PowerManager.PARTIAL_WAKE_LOCK, "CATH:WalletSync");
                lock.setReferenceCounted(false);
                lock.acquire();
            }
            foreground = true;
            signal("backgroundSyncChanged");
        } catch (RuntimeException ex) {
            requested = false;
            failed = true;
            stopSelf();
            signal("backgroundSyncChanged");
        }
        return START_NOT_STICKY;
    }

    // Android 15+ may enforce a dataSync quota when the app targets a newer SDK.
    // The compile target can be older; the matching runtime callback remains available.
    public void onTimeout(int startId, int fgsType) {
        requested = false;
        failed = true;
        stopForeground(STOP_FOREGROUND_REMOVE);
        stopSelf(startId);
        signal("backgroundSyncChanged");
    }
    @Override public void onDestroy() {
        if (lock != null && lock.isHeld()) lock.release();
        requested = false;
        foreground = false;
        stopForeground(STOP_FOREGROUND_REMOVE);
        super.onDestroy();
        signal("backgroundSyncChanged");
    }
    @Override public IBinder onBind(Intent intent) { return null; }
}

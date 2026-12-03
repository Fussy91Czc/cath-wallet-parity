package eu.lajkto.cathwallet;

import android.app.Notification;
import android.app.NotificationChannel;
import android.app.NotificationManager;
import android.app.PendingIntent;
import android.app.Service;
import android.content.Context;
import android.content.Intent;
import android.content.pm.ServiceInfo;
import android.content.res.Configuration;
import android.os.Build;
import android.os.IBinder;
import android.os.PowerManager;
import java.util.Locale;
import java.util.concurrent.atomic.AtomicBoolean;

public final class CathMiningService extends Service {
    private static final String CHANNEL="cath_cpu_mining";
    private static final int ID=43335;
    private static final AtomicBoolean stopRequested=new AtomicBoolean(false);
    private static volatile boolean active;
    private PowerManager.WakeLock wakeLock;
    static void prepare() { stopRequested.set(false); }
    public static boolean consumeStopRequest() { return stopRequested.getAndSet(false); }
    static void refreshLanguage(Context c) {
        if (active) {
            try { c.startService(new Intent(c,CathMiningService.class).setAction("refresh")); }
            catch (RuntimeException ignored) { }
        }
    }
    private Context localized() {
        String code=getSharedPreferences(CathActivity.PREFS,MODE_PRIVATE).getString("language","cs");
        Configuration cfg=new Configuration(getResources().getConfiguration());
        cfg.setLocale(Locale.forLanguageTag(code));
        return createConfigurationContext(cfg);
    }
    @Override public int onStartCommand(Intent intent,int flags,int startId) {
        if (intent==null || "stop".equals(intent.getAction())) {
            stopRequested.set(true); stopSelf(); return START_NOT_STICKY;
        }
        Context c=localized();
        NotificationManager manager=getSystemService(NotificationManager.class);
        manager.createNotificationChannel(new NotificationChannel(CHANNEL,c.getString(R.string.mining_channel),NotificationManager.IMPORTANCE_LOW));
        PendingIntent open=PendingIntent.getActivity(this,1,new Intent(this,CathActivity.class)
            .setFlags(Intent.FLAG_ACTIVITY_SINGLE_TOP),PendingIntent.FLAG_IMMUTABLE|PendingIntent.FLAG_UPDATE_CURRENT);
        PendingIntent halt=PendingIntent.getService(this,2,new Intent(this,CathMiningService.class).setAction("stop"),
            PendingIntent.FLAG_IMMUTABLE|PendingIntent.FLAG_UPDATE_CURRENT);
        Notification n=new Notification.Builder(this,CHANNEL).setSmallIcon(android.R.drawable.stat_notify_sync)
            .setContentTitle(c.getString(R.string.mining_title)).setContentText(c.getString(R.string.mining_body))
            .setContentIntent(open).setOngoing(true).setOnlyAlertOnce(true).addAction(
                new Notification.Action.Builder(null,c.getString(R.string.mining_stop),halt).build()).build();
        try {
            if (Build.VERSION.SDK_INT>=34) startForeground(ID,n,ServiceInfo.FOREGROUND_SERVICE_TYPE_SPECIAL_USE);
            else startForeground(ID,n);
            if (wakeLock==null) {
                wakeLock=getSystemService(PowerManager.class).newWakeLock(PowerManager.PARTIAL_WAKE_LOCK,"CATH:CpuMining");
                wakeLock.setReferenceCounted(false); wakeLock.acquire();
            }
            active=true;
        } catch (RuntimeException ex) {
            stopRequested.set(true); stopSelf();
        }
        return START_NOT_STICKY;
    }
    @Override public void onTaskRemoved(Intent rootIntent) {
        stopRequested.set(true); stopSelf();
    }
    @Override public void onDestroy() {
        active=false;
        if (wakeLock!=null && wakeLock.isHeld()) wakeLock.release();
        stopForeground(STOP_FOREGROUND_REMOVE);
        super.onDestroy();
    }
    @Override public void onTrimMemory(int level) {
        super.onTrimMemory(level);
        MiningDeviceState.onTrimMemory(level);
    }
    @Override public void onLowMemory() {
        super.onLowMemory();
        MiningDeviceState.onLowMemory();
    }
    @Override public IBinder onBind(Intent intent) { return null; }
}

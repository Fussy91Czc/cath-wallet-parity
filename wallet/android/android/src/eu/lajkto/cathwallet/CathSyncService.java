package eu.lajkto.cathwallet;
import android.app.*;
import android.content.*;
import android.content.pm.ServiceInfo;
import android.os.*;
import static eu.lajkto.cathwallet.WalletExtras.*;

public final class CathSyncService extends Service {
    private static final String CHANNEL="cath_sync";
    private static volatile boolean requested;
    private PowerManager.WakeLock lock;
    public static synchronized void run(boolean needed){
        CathActivity a=activity();if(a==null||requested==needed)return;
        try{
            if(needed)a.startForegroundService(new Intent(a,CathSyncService.class));else a.stopService(new Intent(a,CathSyncService.class));
            requested=needed;
        }catch(RuntimeException ignored){requested=false;}
    }
    @Override public int onStartCommand(Intent intent,int flags,int startId){
        NotificationManager manager=getSystemService(NotificationManager.class);
        String title=label(this,"Synchronizace CATH","CATH synchronization","CATH-Synchronisierung");
        manager.createNotificationChannel(new NotificationChannel(CHANNEL,title,NotificationManager.IMPORTANCE_LOW));
        PendingIntent open=PendingIntent.getActivity(this,10,new Intent(this,CathActivity.class).setFlags(Intent.FLAG_ACTIVITY_SINGLE_TOP),PendingIntent.FLAG_IMMUTABLE|PendingIntent.FLAG_UPDATE_CURRENT);
        Notification n=new Notification.Builder(this,CHANNEL).setSmallIcon(android.R.drawable.stat_notify_sync)
            .setContentTitle(title).setContentText(label(this,"Stahuji data peněženky na pozadí.","Downloading wallet data in the background.","Wallet-Daten werden im Hintergrund geladen."))
            .setContentIntent(open).setOngoing(true).setOnlyAlertOnce(true).build();
        try{
            if(Build.VERSION.SDK_INT>=29)startForeground(7115,n,ServiceInfo.FOREGROUND_SERVICE_TYPE_DATA_SYNC);else startForeground(7115,n);
            if(lock==null){lock=getSystemService(PowerManager.class).newWakeLock(PowerManager.PARTIAL_WAKE_LOCK,"CATH:WalletSync");lock.setReferenceCounted(false);lock.acquire();}
        }catch(RuntimeException ex){requested=false;stopSelf();}
        return START_NOT_STICKY;
    }
    @Override public void onDestroy(){if(lock!=null&&lock.isHeld())lock.release();stopForeground(STOP_FOREGROUND_REMOVE);super.onDestroy();}
    @Override public IBinder onBind(Intent intent){return null;}
}

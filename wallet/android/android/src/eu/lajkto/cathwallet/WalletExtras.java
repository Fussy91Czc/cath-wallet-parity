package eu.lajkto.cathwallet;

import android.Manifest;
import android.app.*;
import android.content.*;
import android.content.pm.PackageManager;
import android.graphics.Bitmap;
import android.graphics.Color;
import android.media.AudioAttributes;
import android.net.Uri;
import android.os.Build;
import android.provider.Settings;
import android.widget.ImageView;
import com.google.zxing.BarcodeFormat;
import com.google.zxing.qrcode.QRCodeWriter;
import com.google.zxing.common.BitMatrix;

public final class WalletExtras {
    static final int SOUND=7110, SCAN=7111, CAMERA=7112;
    static native void event(String type,String book,String value);
    static CathActivity activity(){return CathActivity.currentActivity();}
    static SharedPreferences prefs(Context c){return c.getSharedPreferences(CathActivity.PREFS,Context.MODE_PRIVATE);}
    static String label(Context c,String cs,String en,String de){
        String lang=prefs(c).getString("language","cs");
        return "en".equals(lang)?en:"de".equals(lang)?de:cs;
    }
    static String text(String cs,String en,String de){return label(activity(),cs,en,de);}
    static void message(String cs,String en,String de){event("status","",text(cs,en,de));}
    public static boolean alerts(){CathActivity a=activity();return a!=null&&prefs(a).getBoolean("alerts",true);}
    public static boolean sound(){CathActivity a=activity();return a!=null&&prefs(a).getBoolean("sound",true);}
    public static boolean custom(){CathActivity a=activity();return a!=null&&prefs(a).contains("soundUri");}
    static void permission(CathActivity a){
        if (Build.VERSION.SDK_INT>=33 && a.checkSelfPermission(Manifest.permission.POST_NOTIFICATIONS)!=PackageManager.PERMISSION_GRANTED)
            a.runOnUiThread(()->a.requestPermissions(new String[]{Manifest.permission.POST_NOTIFICATIONS},7113));
    }
    public static void setAlerts(boolean enabled){CathActivity a=activity();if(a==null)return;prefs(a).edit().putBoolean("alerts",enabled).apply();if(enabled)permission(a);}
    public static void setSound(boolean enabled){CathActivity a=activity();if(a!=null)prefs(a).edit().putBoolean("sound",enabled).apply();}
    public static void chooseSound(){
        CathActivity a=activity();if(a==null)return;
        a.runOnUiThread(()->{try{a.startActivityForResult(new Intent(Intent.ACTION_OPEN_DOCUMENT).addCategory(Intent.CATEGORY_OPENABLE)
            .setType("audio/*").addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION|Intent.FLAG_GRANT_PERSISTABLE_URI_PERMISSION),SOUND);}
            catch(RuntimeException ex){message("Výběr zvuku není dostupný.","The sound picker is unavailable.","Die Tonauswahl ist nicht verfügbar.");}});
    }
    static void changeUri(CathActivity a,Uri uri){
        String old=prefs(a).getString("soundUri","");
        if(uri!=null&&uri.toString().equals(old))return;
        if(uri==null)prefs(a).edit().remove("soundUri").apply();
        else prefs(a).edit().putString("soundUri",uri.toString()).apply();
        if(!old.isEmpty())try{a.getContentResolver().releasePersistableUriPermission(Uri.parse(old),Intent.FLAG_GRANT_READ_URI_PERMISSION);}catch(RuntimeException ignored){}
        event("settings","","");
    }
    public static void defaultSound(){CathActivity a=activity();if(a!=null)changeUri(a,null);}
    static void activityResult(CathActivity a,int request,int result,Intent data){
        if(result!=Activity.RESULT_OK||data==null)return;
        if(request==SOUND&&data.getData()!=null){
            try{Uri uri=data.getData();a.getContentResolver().takePersistableUriPermission(uri,Intent.FLAG_GRANT_READ_URI_PERMISSION);
                changeUri(a,uri);}
            catch(RuntimeException ex){message("Soubor zvuku se nepodařilo zpřístupnit.","Could not access the sound file.","Die Tondatei ist nicht zugänglich.");}
        }else if(request==SCAN){String actual=data.getStringExtra("address");if(valid(actual))event("scan","",actual);}
    }
    public static void payment(String id){
        CathActivity a=activity();if(a==null||!alerts()||id==null||!id.matches("[0-9a-fA-F]{64}"))return;
        NotificationManager manager=a.getSystemService(NotificationManager.class);
        if(!manager.areNotificationsEnabled())return;
        String uri=prefs(a).getString("soundUri","");
        boolean play=sound();
        String channel=!play?"cath_pay_silent":uri.isEmpty()?"cath_pay_default":"cath_pay_"+Integer.toHexString(uri.hashCode());
        NotificationChannel ch=new NotificationChannel(channel,text("Příchozí platby","Incoming payments","Zahlungseingänge"),NotificationManager.IMPORTANCE_DEFAULT);
        ch.setSound(play?(uri.isEmpty()?Settings.System.DEFAULT_NOTIFICATION_URI:Uri.parse(uri)):null,
            new AudioAttributes.Builder().setUsage(AudioAttributes.USAGE_NOTIFICATION).build());
        try{
            manager.createNotificationChannel(ch);
            PendingIntent open=PendingIntent.getActivity(a,3,new Intent(a,CathActivity.class).setFlags(Intent.FLAG_ACTIVITY_SINGLE_TOP),PendingIntent.FLAG_IMMUTABLE|PendingIntent.FLAG_UPDATE_CURRENT);
            Notification n=new Notification.Builder(a,channel).setSmallIcon(android.R.drawable.stat_notify_more)
                .setContentTitle("CATH Wallet").setContentText(text("Nová příchozí platba","New incoming payment","Neue eingehende Zahlung"))
                .setContentIntent(open).setVisibility(Notification.VISIBILITY_PRIVATE).setAutoCancel(true).build();
            manager.notify(id,7100,n);
        }catch(RuntimeException ex){message("Oznámení se nepodařilo zobrazit. Zkontroluj zvuk a oprávnění.","Could not show the notification. Check sound and permission.","Benachrichtigung fehlgeschlagen. Ton und Berechtigung prüfen.");}
    }
    static boolean valid(String s){return s!=null&&s.matches("C[1-9A-HJ-NP-Za-km-z]{94}(?:[1-9A-HJ-NP-Za-km-z]{11})?");}
    public static void showQr(String address){
        CathActivity a=activity();if(a==null||!valid(address))return;
        a.runOnUiThread(()->{try{
            int size=Math.min(720,(int)(a.getResources().getDisplayMetrics().widthPixels*0.76));
            BitMatrix m=new QRCodeWriter().encode(address,BarcodeFormat.QR_CODE,size,size);
            int[] pixels=new int[size*size];
            for(int y=0;y<size;y++)for(int x=0;x<size;x++)pixels[y*size+x]=m.get(x,y)?Color.BLACK:Color.WHITE;
            ImageView view=new ImageView(a);view.setImageBitmap(Bitmap.createBitmap(pixels,size,size,Bitmap.Config.ARGB_8888));
            view.setContentDescription(address);view.setAdjustViewBounds(true);
            new AlertDialog.Builder(a).setTitle(text("Příjmová adresa CATH","CATH receiving address","CATH-Empfangsadresse")).setView(view).setPositiveButton(android.R.string.ok,null).show();
        }catch(Exception ex){message("QR kód se nepodařilo vytvořit.","Could not create QR code.","QR-Code konnte nicht erstellt werden.");}});
    }
    public static void scan(){
        CathActivity a=activity();if(a==null)return;
        a.runOnUiThread(()->{if(a.checkSelfPermission(Manifest.permission.CAMERA)!=PackageManager.PERMISSION_GRANTED)
            a.requestPermissions(new String[]{Manifest.permission.CAMERA},CAMERA);
            else a.startActivityForResult(new Intent(a,WalletScanner.class),SCAN);});
    }
}

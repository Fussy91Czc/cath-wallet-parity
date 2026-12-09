package eu.lajkto.cathwallet;

import android.Manifest;
import android.content.Context;
import android.content.Intent;
import android.content.pm.PackageManager;
import android.os.Build;
import android.os.Bundle;
import android.view.WindowManager;
import java.lang.ref.WeakReference;
import org.qtproject.qt.android.bindings.QtActivity;

public final class CathActivity extends QtActivity {
    private static volatile WeakReference<CathActivity> current = new WeakReference<>(null);
    static CathActivity currentActivity() { return current.get(); }
    static final String PREFS = "cath_interface";
    @Override public void onCreate(Bundle state) {
        current = new WeakReference<>(this);
        applyCapture();
        super.onCreate(state);
        if (Build.VERSION.SDK_INT >= 33) setRecentsScreenshotEnabled(false);
        if(WalletExtras.alerts() && !getSharedPreferences(PREFS,MODE_PRIVATE).getBoolean("alertsAsked",false)) {
            getSharedPreferences(PREFS,MODE_PRIVATE).edit().putBoolean("alertsAsked",true).apply();
            WalletExtras.permission(this);
        }
    }
    @Override protected void onActivityResult(int request,int result,Intent data) {
        super.onActivityResult(request,result,data); WalletExtras.activityResult(this,request,result,data);
    }
    @Override public void onRequestPermissionsResult(int request,String[] perms,int[] results) {
        super.onRequestPermissionsResult(request,perms,results);
        if(request==WalletExtras.CAMERA && results.length>0 && results[0]==PackageManager.PERMISSION_GRANTED)WalletExtras.scan();
    }
    @Override public void onPause() {
        // Do not let the system capture an open wallet in Recent Apps even
        // when the user has opted in to normal foreground screenshots.
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_SECURE);
        super.onPause();
    }
    @Override public void onResume() { super.onResume(); applyCapture(); }
    @Override public void onStop() { super.onStop(); WalletSecurity.cancel(); }
    private void applyCapture() {
        if (getSharedPreferences(PREFS, MODE_PRIVATE).getBoolean("screenshots", false))
            getWindow().clearFlags(WindowManager.LayoutParams.FLAG_SECURE);
        else getWindow().addFlags(WindowManager.LayoutParams.FLAG_SECURE);
    }
    public static boolean screenshotsAllowed() {
        CathActivity a=current.get();
        return a!=null && a.getSharedPreferences(PREFS, MODE_PRIVATE).getBoolean("screenshots", false);
    }
    public static void allowScreenshots(boolean allow) {
        CathActivity a=current.get();
        if (a==null) return;
        a.getSharedPreferences(PREFS, MODE_PRIVATE).edit().putBoolean("screenshots",allow).apply();
        a.runOnUiThread(a::applyCapture);
    }
    public static void setWalletLanguage(String language) {
        CathActivity a=current.get();
        if (a==null) return;
        a.getSharedPreferences(PREFS, MODE_PRIVATE).edit().putString("language",language).apply();
        CathMiningService.refreshLanguage(a);
    }
    public static boolean startMiningService() {
        CathActivity a=current.get();
        if (a==null) return false;
        try {
            if (Build.VERSION.SDK_INT>=33 && a.checkSelfPermission(Manifest.permission.POST_NOTIFICATIONS)!=PackageManager.PERMISSION_GRANTED
                    && !a.getSharedPreferences(PREFS, MODE_PRIVATE).getBoolean("notificationAsked",false)) {
                a.getSharedPreferences(PREFS, MODE_PRIVATE).edit().putBoolean("notificationAsked",true).apply();
                a.runOnUiThread(()->a.requestPermissions(new String[]{Manifest.permission.POST_NOTIFICATIONS},43335));
            }
            CathMiningService.prepare();
            a.startForegroundService(new Intent(a,CathMiningService.class));
            return true;
        } catch (RuntimeException ex) { return false; }
    }
    public static void stopMiningService() {
        CathActivity a=current.get();
        if (a!=null) a.stopService(new Intent(a,CathMiningService.class));
    }
}

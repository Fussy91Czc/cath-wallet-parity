package eu.lajkto.cathwallet;

import android.app.Activity;
import android.content.ContentProvider;
import android.content.ContentValues;
import android.content.Intent;
import android.content.pm.PackageInfo;
import android.content.pm.PackageManager;
import android.content.pm.Signature;
import android.database.Cursor;
import android.database.MatrixCursor;
import android.net.Uri;
import android.os.Build;
import android.os.ParcelFileDescriptor;
import android.provider.OpenableColumns;
import android.provider.Settings;

import java.io.File;
import java.io.FileNotFoundException;
import java.security.MessageDigest;

public final class CathUpdateProvider extends ContentProvider {
    private static final String PACKAGE = "eu.lajkto.cathwallet";
    private static final String TYPE = "application/vnd.android.package-archive";
    private static final Uri UPDATE = Uri.parse("content://" + PACKAGE + ".update/apk");
    private static final String PIN = "d5c0d2bde9b49696bd193b530dea325313074a521ecc519f2ed396da34b350fb";

    public static String path(Activity activity) {
        return new File(activity.getCacheDir(), "cath-update.apk").getPath();
    }

    private static long version(PackageInfo info) {
        return Build.VERSION.SDK_INT >= 28 ? info.getLongVersionCode() : info.versionCode;
    }

    public static boolean verify(Activity activity, String candidate, String release) {
        if (!activity.getPackageName().equals(PACKAGE) || candidate == null) return false;
        try {
            PackageManager manager = activity.getPackageManager();
            int flags = Build.VERSION.SDK_INT >= 28
                ? PackageManager.GET_SIGNING_CERTIFICATES : PackageManager.GET_SIGNATURES;
            PackageInfo installed = manager.getPackageInfo(PACKAGE, 0);
            PackageInfo info = manager.getPackageArchiveInfo(candidate, flags);
            if (info == null || !PACKAGE.equals(info.packageName)
                    || !release.equals(info.versionName) || version(info) <= version(installed)) return false;
            Signature[] signing = Build.VERSION.SDK_INT >= 28
                ? (info.signingInfo == null ? null : info.signingInfo.getApkContentsSigners())
                : info.signatures;
            if (signing == null || signing.length != 1) return false;
            byte[] digest = MessageDigest.getInstance("SHA-256").digest(signing[0].toByteArray());
            StringBuilder hex = new StringBuilder();
            for (byte b : digest) hex.append(Character.forDigit((b & 0xff) >>> 4, 16))
                                     .append(Character.forDigit(b & 15, 16));
            return PIN.contentEquals(hex);
        } catch (Exception e) {
            return false;
        }
    }

    public static boolean install(Activity activity, String release) {
        if (!verify(activity, path(activity), release)) return false;
        activity.runOnUiThread(() -> {
            try {
                if (!activity.getPackageManager().canRequestPackageInstalls()) {
                    activity.startActivity(new Intent(Settings.ACTION_MANAGE_UNKNOWN_APP_SOURCES,
                                                       Uri.parse("package:" + PACKAGE)));
                    return;
                }
                Intent install = new Intent(Intent.ACTION_VIEW);
                install.setDataAndType(UPDATE, TYPE);
                install.addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION);
                activity.startActivity(install);
            } catch (android.content.ActivityNotFoundException | SecurityException e) {
                android.widget.Toast.makeText(activity, "CATH Wallet", android.widget.Toast.LENGTH_SHORT).show();
            }
        });
        return true;
    }

    @Override public boolean onCreate() { return true; }
    @Override public String getType(Uri uri) { return UPDATE.equals(uri) ? TYPE : null; }

    @Override public ParcelFileDescriptor openFile(Uri uri, String mode) throws FileNotFoundException {
        if (!UPDATE.equals(uri) || !"r".equals(mode)) throw new FileNotFoundException();
        return ParcelFileDescriptor.open(new File(getContext().getCacheDir(), "cath-update.apk"),
                                         ParcelFileDescriptor.MODE_READ_ONLY);
    }

    @Override public Cursor query(Uri uri, String[] projection, String selection, String[] args, String order) {
        if (!UPDATE.equals(uri)) throw new IllegalArgumentException("Unsupported update URI");
        if (projection == null) projection = new String[]{OpenableColumns.DISPLAY_NAME, OpenableColumns.SIZE};
        MatrixCursor result = new MatrixCursor(projection);
        MatrixCursor.RowBuilder row = result.newRow();
        for (String column : projection) {
            if (OpenableColumns.DISPLAY_NAME.equals(column)) row.add("CATH-Wallet.apk");
            else if (OpenableColumns.SIZE.equals(column)) row.add(new File(getContext().getCacheDir(), "cath-update.apk").length());
            else row.add(null);
        }
        return result;
    }

    @Override public Uri insert(Uri uri, ContentValues values) { throw new UnsupportedOperationException(); }
    @Override public int update(Uri uri, ContentValues values, String selection, String[] args) { throw new UnsupportedOperationException(); }
    @Override public int delete(Uri uri, String selection, String[] args) { throw new UnsupportedOperationException(); }
}

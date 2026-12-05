package eu.lajkto.cathwallet;

import android.content.Context;
import android.net.Uri;
import android.os.ParcelFileDescriptor;
import java.io.ByteArrayOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.util.Arrays;

/** Files selected through the Android document picker. Handles ciphertext only. */
public final class PqBackupDocuments {
    private static final int MAX_BYTES = 64 * 1024;

    private PqBackupDocuments() {}

    private static boolean isDocument(Uri uri) {
        return "content".equals(uri.getScheme()) && uri.getAuthority() != null;
    }

    public static byte[] read(Context context, String location, int limit) {
        Uri uri = Uri.parse(location);
        if (!isDocument(uri) || limit <= 0 || limit > MAX_BYTES) return null;
        try (InputStream in = context.getContentResolver().openInputStream(uri)) {
            if (in == null) return null;
            ByteArrayOutputStream contents = new ByteArrayOutputStream();
            byte[] block = new byte[4096];
            int count;
            while ((count = in.read(block)) != -1) {
                if (count == 0 || count > limit - contents.size()) return null;
                contents.write(block, 0, count);
            }
            return contents.size() == 0 ? null : contents.toByteArray();
        } catch (IOException | RuntimeException e) {
            return null;
        }
    }

    public static synchronized boolean writeNew(Context context, String location, byte[] encrypted) {
        Uri uri = Uri.parse(location);
        if (!isDocument(uri) || encrypted == null || encrypted.length == 0 || encrypted.length > MAX_BYTES)
            return false;
        try {
            // "rw" preserves prior contents. Refuse a nonempty or non-seekable destination.
            ParcelFileDescriptor descriptor = context.getContentResolver().openFileDescriptor(uri, "rw");
            if (descriptor == null) return false;
            try (ParcelFileDescriptor.AutoCloseOutputStream out =
                     new ParcelFileDescriptor.AutoCloseOutputStream(descriptor)) {
                if (out.getChannel().size() != 0) return false;
                out.write(encrypted);
                out.flush();
                out.getFD().sync();
            }
            return Arrays.equals(encrypted, read(context, location, encrypted.length));
        } catch (IOException | RuntimeException e) {
            return false;
        }
    }
}

package eu.lajkto.cathwallet;

import android.content.Context;
import android.net.Uri;
import android.os.ParcelFileDescriptor;
import java.io.IOException;

/** Read/write only the document selected by the system picker, never a path. */
public final class ChainSnapshotDocuments {
    private ChainSnapshotDocuments() {}

    // Ownership of a successful descriptor is transferred to native QFile.
    // "rw" never truncates an existing document.
    public static int open(Context context, String request, boolean output) {
        if (context == null || request == null || request.length() > 4096) return -1;
        try {
            Uri uri = Uri.parse(request);
            if (!"content".equals(uri.getScheme()) || uri.getAuthority() == null) return -1;
            try (ParcelFileDescriptor file = context.getContentResolver()
                 .openFileDescriptor(uri, output ? "rw" : "r")) {
                if (file == null) return -1;
                return file.detachFd();
            }
        } catch (IOException | RuntimeException e) {
            return -1;
        }
    }
}

package io.github.korniza.qrqdelta;

import android.content.ClipData;
import android.content.Context;
import android.content.Intent;
import android.net.Uri;
import androidx.core.content.FileProvider;
import java.io.File;

/** Android's share sheet for a text file of ours. The file must be under res/xml/shared_paths.xml's directory. */
public final class Share {
    private Share() {}

    /** False when Android wouldn't open the share sheet. */
    public static boolean textFile(Context context, String path) {
        try {
            String label = context.getApplicationInfo().loadLabel(context.getPackageManager()) + " log";
            Uri uri = FileProvider.getUriForFile(context, context.getPackageName() + ".shared", new File(path));
            Intent send = new Intent(Intent.ACTION_SEND)
                    .setType("text/plain")
                    .putExtra(Intent.EXTRA_STREAM, uri)
                    .putExtra(Intent.EXTRA_SUBJECT, label)
                    .addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION);
            // The grant follows the ClipData: the chooser passes it on to the app picked.
            send.setClipData(ClipData.newRawUri(label, uri));
            context.startActivity(Intent.createChooser(send, null));
            return true;
        } catch (RuntimeException e) {
            android.util.Log.e("QRQ-Delta", "share", e);
            return false;
        }
    }
}

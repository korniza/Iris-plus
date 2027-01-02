package io.github.korniza.qrqdelta;

import android.content.ClipData;
import android.content.Context;
import android.content.Intent;
import android.net.Uri;
import android.provider.MediaStore;
import android.webkit.MimeTypeMap;
import androidx.core.content.FileProvider;
import java.io.File;
import java.util.Locale;

/** Our files in other apps' hands: the share sheet, an app to open one, and the camera's. Each must be under one of res/xml/shared_paths.xml's directories. */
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

    private static Uri uri(Context context, String path) {
        return FileProvider.getUriForFile(context, context.getPackageName() + ".shared", new File(path));
    }

    /** A received file, to an app that opens it or to the share sheet. False when there is none. */
    public static boolean file(Context context, String path, boolean open) {
        try {
            Uri uri = uri(context, path);
            String name = new File(path).getName();
            String type = MimeTypeMap.getSingleton().getMimeTypeFromExtension(
                    name.substring(name.lastIndexOf('.') + 1).toLowerCase(Locale.ROOT));
            if (type == null) type = "application/octet-stream";
            Intent intent = open
                    ? new Intent(Intent.ACTION_VIEW).setDataAndType(uri, type)
                    : new Intent(Intent.ACTION_SEND).setType(type).putExtra(Intent.EXTRA_STREAM, uri);
            intent.setClipData(ClipData.newRawUri(name, uri));
            intent.addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION);
            context.startActivity(open ? intent : Intent.createChooser(intent, null));
            return true;
        } catch (RuntimeException e) {  // ActivityNotFoundException is one
            android.util.Log.e("QRQ-Delta", "file", e);
            return false;
        }
    }

    /**
     * The camera app, to put its picture at this path. Not waited for: the path has it once
     * our activity is in front again. Needs no CAMERA permission, as long as the manifest doesn't ask for it.
     */
    public static boolean takePhoto(Context context, String path) {
        try {
            Uri uri = uri(context, path);
            Intent intent = new Intent(MediaStore.ACTION_IMAGE_CAPTURE).putExtra(MediaStore.EXTRA_OUTPUT, uri);
            intent.setClipData(ClipData.newRawUri("photo", uri));
            intent.addFlags(Intent.FLAG_GRANT_WRITE_URI_PERMISSION | Intent.FLAG_GRANT_READ_URI_PERMISSION);
            context.startActivity(intent);
            return true;
        } catch (RuntimeException e) {
            android.util.Log.e("QRQ-Delta", "takePhoto", e);
            return false;
        }
    }
}

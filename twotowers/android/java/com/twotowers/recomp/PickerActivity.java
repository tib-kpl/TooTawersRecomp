package com.twotowers.recomp;

import android.app.Activity;
import android.content.Intent;
import android.database.Cursor;
import android.net.Uri;
import android.os.Bundle;
import android.os.ParcelFileDescriptor;
import android.provider.OpenableColumns;
import java.io.File;
import java.io.FileOutputStream;

/**
 * The disc image chooser: the system's document picker (ACTION_OPEN_DOCUMENT: no storage permission), started by the native
 * app (android_disc.c) and gone again as soon as it has answered. The answer is a small file in the app's files folder,
 * picker_result.txt: "ok", the file descriptor of the opened document (detached: the native side owns it now), the
 * document's name and its size, or "cancel" / "error" and a reason. The app is native (a NativeActivity with no Java of its
 * own), so a file is the whole of the exchange.
 */
public class PickerActivity extends Activity {
    private static final int REQ = 7;
    private File result;

    @Override
    protected void onCreate(Bundle b) {
        super.onCreate(b);
        result = new File(getIntent().getStringExtra("result"));
        if (b != null) return;   // (recreated while the picker is up: its answer still comes to onActivityResult)
        Intent i = new Intent(Intent.ACTION_OPEN_DOCUMENT);
        i.addCategory(Intent.CATEGORY_OPENABLE);
        i.setType("*/*");
        i.putExtra(Intent.EXTRA_MIME_TYPES, new String[] { "application/x-iso9660-image", "application/octet-stream", "application/x-cd-image", "*/*" });
        try {
            startActivityForResult(i, REQ);
        } catch (Exception e) {
            write("error\nNo file picker is available on this device (" + e.getMessage() + ").\n");
            finish();
        }
    }

    @Override
    protected void onActivityResult(int req, int code, Intent data) {
        super.onActivityResult(req, code, data);
        if (req != REQ) { finish(); return; }
        if (code != RESULT_OK || data == null || data.getData() == null) { write("cancel\n"); finish(); return; }
        Uri uri = data.getData();
        try {
            String name = "disc.iso";
            long size = -1;
            Cursor c = getContentResolver().query(uri, null, null, null, null);
            if (c != null) {
                try {
                    if (c.moveToFirst()) {
                        int n = c.getColumnIndex(OpenableColumns.DISPLAY_NAME), s = c.getColumnIndex(OpenableColumns.SIZE);
                        if (n >= 0 && !c.isNull(n)) name = c.getString(n);
                        if (s >= 0 && !c.isNull(s)) size = c.getLong(s);
                    }
                } finally { c.close(); }
            }
            ParcelFileDescriptor pfd = getContentResolver().openFileDescriptor(uri, "r");
            if (pfd == null) { write("error\nThe file could not be opened.\n"); finish(); return; }
            if (size < 0) size = pfd.getStatSize();
            int fd = pfd.detachFd();
            write("ok\n" + fd + "\n" + name.replace('\n', ' ') + "\n" + size + "\n");
        } catch (Exception e) {
            write("error\n" + e.getMessage() + "\n");
        }
        finish();
    }

    private void write(String s) {
        try {
            File tmp = new File(result.getPath() + ".tmp");
            FileOutputStream o = new FileOutputStream(tmp);
            o.write(s.getBytes("UTF-8"));
            o.close();
            tmp.renameTo(result);
        } catch (Exception e) { }
    }
}

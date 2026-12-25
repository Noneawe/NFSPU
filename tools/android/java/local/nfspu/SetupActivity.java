package local.nfspu;

import android.app.Activity;
import android.app.AlertDialog;
import android.content.Intent;
import android.net.Uri;
import android.os.Bundle;
import java.io.*;
import java.util.zip.*;

/** The launcher.  The game files are not in the APK: the first start asks for
 *  nfspu.zip (the handheld package) and unpacks it. */
public class SetupActivity extends Activity {
    private static final int PICK = 1;

    @Override
    protected void onCreate(Bundle state) {
        super.onCreate(state);
        if (new File(getFilesDir(), "installed").exists()) play();
        else pick();
    }

    private void play() {
        startActivity(new Intent(this, GameActivity.class));
        finish();
    }

    private void pick() {
        new AlertDialog.Builder(this)
                .setMessage("Game files are missing. Choose nfspu.zip (the package with your own game added, see README).")
                .setCancelable(false)
                .setPositiveButton("Choose", (d, w) -> startActivityForResult(
                        new Intent(Intent.ACTION_OPEN_DOCUMENT).addCategory(Intent.CATEGORY_OPENABLE).setType("application/zip"), PICK))
                .setNegativeButton("Quit", (d, w) -> finish())
                .show();
    }

    @Override
    protected void onActivityResult(int request, int result, Intent data) {
        super.onActivityResult(request, result, data);
        if (request != PICK) return;
        if (result != RESULT_OK || data == null) {
            pick();
            return;
        }
        AlertDialog busy = new AlertDialog.Builder(this).setMessage("Unpacking…").setCancelable(false).show();
        Uri uri = data.getData();
        new Thread(() -> {
            String error = unpack(uri);
            runOnUiThread(() -> {
                busy.dismiss();
                if (error != null) {
                    new AlertDialog.Builder(this).setMessage(error).setPositiveButton("OK", (d, w) -> pick()).show();
                    return;
                }
                play();
            });
        }).start();
    }

    /** nfspu/game/** and nfspu/registry.reg (or ports/nfspu/...) into the app's files. */
    private String unpack(Uri uri) {
        File files = getFilesDir();
        try (ZipInputStream zip = new ZipInputStream(new BufferedInputStream(getContentResolver().openInputStream(uri)))) {
            boolean exe = false, reg = false;
            for (ZipEntry e; (e = zip.getNextEntry()) != null; ) {
                String n = e.getName();
                int at = n.indexOf("nfspu/");
                if (at < 0 || e.isDirectory()) continue;
                n = n.substring(at + 6);
                if (!n.startsWith("game/") && !n.equals("registry.reg")) continue;
                File out = new File(files, n);
                if (!out.getCanonicalPath().startsWith(files.getCanonicalPath() + "/")) return "Bad path in the zip: " + n;
                out.getParentFile().mkdirs();
                copy(zip, out);
                exe |= n.equals("game/Porsche.exe");
                reg |= n.equals("registry.reg");
            }
            if (!exe || !reg) return "Not nfspu.zip: game/Porsche.exe or registry.reg is missing.";
            new File(files, "installed").createNewFile();
            return null;
        } catch (IOException ex) {
            return "Unpacking failed: " + ex.getMessage();
        }
    }

    private static void copy(InputStream in, File to) throws IOException {
        byte[] buf = new byte[1 << 16];
        try (OutputStream out = new FileOutputStream(to)) {
            for (int n; (n = in.read(buf)) > 0; ) out.write(buf, 0, n);
        }
    }
}

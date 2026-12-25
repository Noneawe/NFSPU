package local.nfspu;

import android.content.pm.ApplicationInfo;
import android.os.Bundle;
import android.view.InputDevice;
import android.view.KeyEvent;
import java.io.*;
import java.nio.charset.StandardCharsets;
import org.libsdl.app.SDLActivity;

/** The game in SDL's activity; SetupActivity has put its files in place. */
public class GameActivity extends SDLActivity {
    private Overlay overlay;

    @Override
    protected void onCreate(Bundle state) {
        File files = getFilesDir();
        super.onCreate(state);   // loads the libraries; SDL_main waits for the surface
        try {
            prepare(files);
        } catch (Exception e) {
            throw new RuntimeException(e);
        }
        if (!hasPad()) {
            overlay = new Overlay(this);
            mLayout.addView(overlay);
        }
    }

    // nativeSetenv: the setenv of the libc the game reads (Os.setenv misses it under ARM translation)
    private void prepare(File files) throws Exception {
        File fonts = new File(files, "fonts");
        fonts.mkdirs();
        for (String n : getAssets().list("fonts"))
            try (InputStream in = getAssets().open("fonts/" + n)) {
                copy(in, new File(fonts, n));
            }
        // the registry holds absolute paths, as Windows ones under Z: (= "/")
        File reg = new File(files, "registry.reg");
        String game = "Z:" + new File(files, "game").getAbsolutePath().replace('/', '\\');
        byte[] b = new byte[(int) reg.length()];
        try (DataInputStream in = new DataInputStream(new FileInputStream(reg))) {
            in.readFully(b);
        }
        String text = new String(b, StandardCharsets.ISO_8859_1)
                .replaceAll("=sz:Z:[^\r\n]*?\\\\game(?=[\\\\\r\n])",
                        java.util.regex.Matcher.quoteReplacement("=sz:" + game));
        try (OutputStream out = new FileOutputStream(reg)) {
            out.write(text.getBytes(StandardCharsets.ISO_8859_1));
        }
        nativeSetenv("NFS_CWD", new File(files, "game").getAbsolutePath());
        nativeSetenv("NFS_LOG", new File(files, "log.txt").getAbsolutePath());
        nativeSetenv("HLE_FONT_DIR", fonts.getAbsolutePath());
        nativeSetenv("NFS_FULLSCREEN", "1");
        nativeSetenv("NFS_WIDE", "auto");    // the screen's proportions in races
        nativeSetenv("NFS_SCALE", "auto");   // and its pixels
        nativeSetenv("NFS_FPS", "1");        // debug: frame counter at the left edge
        nativeSetenv("SDL_IOS_ORIENTATIONS", "LandscapeLeft LandscapeRight");   // Android reads it too
        nativeSetenv("SDL_ACCELEROMETER_AS_JOYSTICK", "0");
        // SDL restores the GL context only on the thread that pumps events
        nativeSetenv("NFS_GLTHREAD", "0");
        // debugging: adb shell am start ... --es NFS_KEYS "14:click@320x353"
        Bundle x = getIntent().getExtras();
        if (x != null && (getApplicationInfo().flags & ApplicationInfo.FLAG_DEBUGGABLE) != 0)
            for (String k : x.keySet())
                if (k.startsWith("NFS_") || k.startsWith("HLE_") || k.startsWith("SDL_"))
                    nativeSetenv(k, String.valueOf(x.getString(k)).replace("NFSDIR", files.getAbsolutePath()));
    }

    @Override
    protected String[] getLibraries() {
        return new String[] { "SDL2", "main" };
    }

    @Override
    protected String[] getArguments() {
        return new String[] { new File(getFilesDir(), "game/Porsche.exe").getAbsolutePath(),
                new File(getFilesDir(), "registry.reg").getAbsolutePath() };
    }

    private static boolean hasPad() {
        for (int id : InputDevice.getDeviceIds()) {
            InputDevice d = InputDevice.getDevice(id);
            // sticks too: Xiaomi phones have a built-in "uinput-xiaomi" that claims to be a gamepad
            int pad = InputDevice.SOURCE_GAMEPAD | InputDevice.SOURCE_JOYSTICK;
            if (d != null && !d.isVirtual() && (d.getSources() & pad) == pad)
                return true;
        }
        return false;
    }

    /** The system Back button is the pad's Start (Escape). */
    @Override
    public boolean dispatchKeyEvent(KeyEvent e) {
        if (e.getKeyCode() == KeyEvent.KEYCODE_BACK && overlay != null) {
            overlay.start(e.getAction() == KeyEvent.ACTION_DOWN);
            return true;
        }
        return super.dispatchKeyEvent(e);
    }

    /** The guest's memory and globals survive only one run of the game. */
    @Override
    protected void onDestroy() {
        super.onDestroy();
        System.exit(0);
    }

    private static void copy(InputStream in, File to) throws IOException {
        byte[] buf = new byte[1 << 16];
        try (OutputStream out = new FileOutputStream(to)) {
            for (int n; (n = in.read(buf)) > 0; ) out.write(buf, 0, n);
        }
    }
}

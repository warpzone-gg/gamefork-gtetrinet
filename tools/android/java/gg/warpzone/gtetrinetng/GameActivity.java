// gtetrinet-ng — SPDX-License-Identifier: GPL-2.0-or-later
// The Android entry: SDL's activity, plus what the Warpzone launcher hands over (the arguments
// in the string-array extra "warpzone.args", the player key in "warpzone.identity") and fault
// reports of uncaught Java exceptions (sent by the game's native side to Warpzone).
package gg.warpzone.gtetrinetng;

import android.content.Intent;
import android.os.Build;
import android.os.Bundle;
import android.system.Os;
import android.view.DisplayCutout;
import android.view.HapticFeedbackConstants;
import android.view.RoundedCorner;
import android.view.View;
import android.view.WindowInsets;
import android.view.WindowManager;
import org.libsdl.app.SDLActivity;

public class GameActivity extends SDLActivity {
    private static String[] launchArgs = new String[0];
    private static volatile GameActivity current;

    @Override
    protected void onCreate(Bundle state) {
        final Thread.UncaughtExceptionHandler previous = Thread.getDefaultUncaughtExceptionHandler();
        Thread.setDefaultUncaughtExceptionHandler((t, e) -> {
            Thread r = report(e.getClass().getSimpleName(), "uncaught " + e.getClass().getName() + " in " + t.getName());
            try { if (r != null) r.join(4000); } catch (InterruptedException ignored) { }
            if (previous != null) previous.uncaughtException(t, e);
        });
        readLaunch(getIntent());
        super.onCreate(state);
        current = this;
        try {
            if (Build.VERSION.SDK_INT >= 28) {
                // draw under the camera cutout too; the touch keys keep out of it (safe insets)
                WindowManager.LayoutParams lp = getWindow().getAttributes();
                lp.layoutInDisplayCutoutMode = WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_SHORT_EDGES;
                getWindow().setAttributes(lp);
            }
            final View root = getWindow().getDecorView();
            root.addOnLayoutChangeListener((v, l, t, r, b, ol, ot, or, ob) -> sendInsets(v));
        } catch (Throwable ignored) { }
    }

    /** A key click from the vibration motor, as the system keyboard gives: the view's own
     *  haptic feedback (follows the system's touch-vibration setting, needs no permission).
     *  Called from the game thread for touch keys, taps and each column of a swipe. */
    public static void haptic(final boolean light) {
        final GameActivity a = current;
        if (a == null) return;
        a.runOnUiThread(() -> {
            try {
                a.getWindow().getDecorView().performHapticFeedback(
                    light ? HapticFeedbackConstants.CLOCK_TICK : HapticFeedbackConstants.VIRTUAL_KEY);
            } catch (Throwable ignored) { }
        });
    }

    private static native void nativeSetInsets(int l, int t, int r, int b, int w, int h);

    /** The parts of the window the cutout and rounded corners hide, for the touch keys. */
    private static void sendInsets(View v) {
        if (Build.VERSION.SDK_INT < 23) return;
        try {
            WindowInsets in = v.getRootWindowInsets();
            if (in == null) return;
            int l = 0, t = 0, r = 0, b = 0;
            if (Build.VERSION.SDK_INT >= 28) {
                DisplayCutout c = in.getDisplayCutout();
                if (c != null) { l = c.getSafeInsetLeft(); t = c.getSafeInsetTop(); r = c.getSafeInsetRight(); b = c.getSafeInsetBottom(); }
            }
            if (Build.VERSION.SDK_INT >= 31) {
                // a key at 0.3 x radius from both edges stays inside a rounded corner
                int[] pos = {RoundedCorner.POSITION_TOP_LEFT, RoundedCorner.POSITION_TOP_RIGHT,
                             RoundedCorner.POSITION_BOTTOM_RIGHT, RoundedCorner.POSITION_BOTTOM_LEFT};
                int rad = 0;
                for (int p : pos) { RoundedCorner rc = in.getRoundedCorner(p); if (rc != null) rad = Math.max(rad, rc.getRadius()); }
                int k = rad * 3 / 10;
                l = Math.max(l, k); t = Math.max(t, k); r = Math.max(r, k); b = Math.max(b, k);
            }
            nativeSetInsets(l, t, r, b, v.getWidth(), v.getHeight());
        } catch (Throwable ignored) { }
    }

    private static native int nativeAdoptIdentity(String hex);
    private static native int nativeAdoptPlayers(String json);

    /** The launcher starts the game again while it runs (singleInstance: the intent comes here).
     *  A different player key (adopted now: 1) or new arguments (a room, a host, the launcher's
     *  player for seat 1) need a fresh game: the native side keeps its client, accounts and
     *  seats from the start, so the process starts over with the new intent (RestartActivity).
     *  A plain start from the home screen just brings the running game back. */
    @Override
    protected void onNewIntent(Intent intent) {
        super.onNewIntent(intent);
        if (intent == null) return;
        String[] args = intent.getStringArrayExtra("warpzone.args");
        String id = intent.getStringExtra("warpzone.identity");
        String players = intent.getStringExtra("warpzone.players");
        boolean restart = args != null && args.length > 0;
        if (players != null && players.trim().startsWith("[")) {
            // launcher 0.3.26+: all its players (current first) instead of the one key; the
            // account list is re-read from disk every few seconds, only a new primary restarts
            int r;
            try { r = nativeAdoptPlayers(players); } catch (Throwable e) { r = -1; }
            if (r == 1 || (r < 0 && !players.equals(adoptedPlayers))) restart = true;
        } else if (id != null && id.matches("[0-9a-fA-F]{64}")) {
            int r;
            try { r = nativeAdoptIdentity(id); } catch (Throwable e) { r = -1; }
            if (r == 1 || (r < 0 && !id.equalsIgnoreCase(adoptedId))) restart = true;
        }
        if (!restart) return;
        setIntent(intent);
        RestartActivity.restart(this, intent);
    }

    private static String adoptedId = "";
    private static String adoptedPlayers = "";

    private static void readLaunch(Intent intent) {
        if (intent == null) return;
        String[] args = intent.getStringArrayExtra("warpzone.args");
        if (args != null) launchArgs = args;
        String id = intent.getStringExtra("warpzone.identity");
        String players = intent.getStringExtra("warpzone.players");
        try {
            if (players != null && players.trim().startsWith("[")) { Os.setenv("GTN_WARPZONE_PLAYERS", players, true); adoptedPlayers = players; }
            if (id != null && id.matches("[0-9a-fA-F]{64}")) { Os.setenv("GTN_WARPZONE_IDENTITY", id, true); adoptedId = id; }
            if (intent.getBooleanExtra("warpzone.launched", false)) Os.setenv("WARPZONE_LAUNCHED", "1", true);
        } catch (Exception ignored) { }
    }

    @Override
    protected String[] getArguments() { return launchArgs; }

    @Override
    protected String[] getLibraries() { return new String[] {"SDL2", "main"}; }

    /** In the game's libmain.so (src/app/fault.c); blocks until Warpzone answered. */
    private static native void nativeReport(String title, String detail);

    private static Thread report(String title, String detail) {
        Thread t = new Thread(() -> {
            try { nativeReport(title, detail); } catch (Throwable ignored) { }   // libmain not loaded yet
        });
        t.setDaemon(true);
        t.start();
        return t;
    }
}

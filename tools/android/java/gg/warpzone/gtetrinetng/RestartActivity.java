// gtetrinet-ng — SPDX-License-Identifier: GPL-2.0-or-later
// Starts the game over with a new launch intent (another player picked in the Warpzone launcher,
// a room to join). Runs in its own process (":restart" in the manifest), so it can end the game's
// process and then start GameActivity in a fresh one, which reads the intent in onCreate as a
// cold start does. No window of its own.
package gg.warpzone.gtetrinetng;

import android.app.Activity;
import android.content.Intent;
import android.os.Bundle;
import android.os.Process;

public class RestartActivity extends Activity {
    private static final String EXTRA_PID = "gtn.restart.pid";
    private static final String EXTRA_LAUNCH = "gtn.restart.launch";

    /** Called in the game's process: hand the launch intent over and wait to be ended. */
    static void restart(Activity game, Intent launch) {
        Intent i = new Intent(game, RestartActivity.class);
        i.putExtra(EXTRA_PID, Process.myPid());
        i.putExtra(EXTRA_LAUNCH, launch);
        i.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK | Intent.FLAG_ACTIVITY_NO_ANIMATION);
        game.startActivity(i);
    }

    @Override
    protected void onCreate(Bundle state) {
        super.onCreate(state);
        Intent in = getIntent();
        int pid = in.getIntExtra(EXTRA_PID, -1);
        Intent launch = in.getParcelableExtra(EXTRA_LAUNCH);
        if (pid > 0 && pid != Process.myPid()) Process.killProcess(pid);
        Intent next = new Intent(this, GameActivity.class);
        if (launch != null) {
            next.setAction(launch.getAction());
            if (launch.getExtras() != null) next.putExtras(launch.getExtras());
        }
        next.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK | Intent.FLAG_ACTIVITY_CLEAR_TASK);
        startActivity(next);
        finish();
        overridePendingTransition(0, 0);
        Runtime.getRuntime().exit(0);
    }
}

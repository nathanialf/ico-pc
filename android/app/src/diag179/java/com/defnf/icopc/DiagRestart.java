package com.defnf.icopc;

import android.app.Activity;
import android.content.Intent;

// Issue 179's test build alone (android/app/build.gradle adds this folder
// with -PicoDiag179=true; no other build compiles it): the app started
// again by itself between the test's parts and after a lost graphics
// device the process survived (port/platform/window_diag179.c,
// host_android.c ico_android_diag_restart). From the foreground an app may
// start its own activity: the launch intent in a new, cleared task, then
// this process ends, so the next start is a fresh one (the game's memory
// must load at the same address, port/platform/arena.c).
public final class DiagRestart {
    private DiagRestart() {
    }

    public static void restart(final Activity a) {
        a.runOnUiThread(new Runnable() {
            @Override
            public void run() {
                Intent i = a.getPackageManager().getLaunchIntentForPackage(a.getPackageName());
                if (i == null) {
                    return; // the native side's wait runs out: reopen by hand
                }
                i.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK | Intent.FLAG_ACTIVITY_CLEAR_TASK);
                a.startActivity(i);
                a.finishAffinity();
                // the process ends without the native exit handlers (Runtime.exit
                // would run the graphics driver's destructors while the render
                // thread may be inside a wait): the system starts the new task
                android.os.Process.killProcess(android.os.Process.myPid());
            }
        });
    }
}

package com.halo.decomp;

import android.app.Application;

/**
 * The game (HaloActivity) runs in a process of its own, ":game", so that
 * its Java runtime starts fresh for it: nothing the launcher, the disc
 * image import or an earlier game did is left in its heap.
 *
 * There the native libraries are loaded first thing, before the Java side
 * has allocated anything large.
 */
public class HaloApplication extends Application {
    @Override
    public void onCreate() {
        super.onCreate();
        String process = Application.getProcessName();
        if (process == null || !process.endsWith(":game"))
            return;
        try {
            // in SDLActivity's order (HaloActivity.getLibraries); it
            // finds them loaded
            System.loadLibrary("SDL3");
            System.loadLibrary("main");
        } catch (UnsatisfiedLinkError e) {
            // SDLActivity reports it
        }
    }
}

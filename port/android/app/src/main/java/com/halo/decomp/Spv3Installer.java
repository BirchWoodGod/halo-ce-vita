package com.halo.decomp;

import android.app.Activity;
import android.net.Uri;
import android.os.ParcelFileDescriptor;

import java.io.File;
import java.io.IOException;

/**
 * SPV3 from the player's own copy of its release zip (SPV3.3.0.zip), picked
 * with the system's file picker through Import maps, SPV3, Lua (MapImporter). The
 * game's installer (port/linux/src/spv3_installer.c, through
 * port/android/native64/android64_spv3.c) checks the zip and writes SPV3's
 * maps into assets_halo/spv3 and its Lua scripts into lua/spv3, reading the
 * zip where it is: nothing is copied first. A second run resumes or repairs.
 * Then the launcher asks which to play (LauncherActivity).
 *
 * The native 64-bit build only: the older build's library has none of this,
 * and the zip is then left alone as any other.
 */
final class Spv3Installer {
    private Spv3Installer() {
    }

    private static boolean loaded;
    private static boolean available;

    /** the game's library, for the installer (the game may not be running yet) */
    private static synchronized boolean load() {
        if (!loaded) {
            loaded = true;
            try {
                System.loadLibrary("SDL3");
                System.loadLibrary("main");
                nativeCancel();
                available = true;
            } catch (UnsatisfiedLinkError e) {
                available = false;
            }
        }
        return available;
    }

    /** whether SPV3 is installed in the data folder */
    static boolean installed(File dataRoot) {
        return dataRoot != null && new File(dataRoot, "assets_halo/spv3/ui.yelo").isFile();
    }

    /** whether the document is SPV3's release zip (false where this build can't install it) */
    static boolean isRelease(Activity activity, Uri uri) {
        if (!Updater.native64() || !load())
            return false;
        try (ParcelFileDescriptor descriptor = activity.getContentResolver().openFileDescriptor(uri, "r")) {
            return descriptor != null && nativeIsRelease(descriptor.getFd());
        } catch (IOException | RuntimeException e) {
            return false;
        }
    }

    interface Progress {
        void show(String file, long done, long total);
    }

    /** installs SPV3 from the zip: null once done, else what went wrong, for the player */
    static String install(Activity activity, Uri uri, File dataRoot, Progress progress) {
        if (!load())
            return "SPV3 needs the 64-bit build of the app.";
        try (ParcelFileDescriptor descriptor = activity.getContentResolver().openFileDescriptor(uri, "r")) {
            if (descriptor == null)
                return "The zip could not be opened.";
            final String[] result = new String[1];
            Thread worker = new Thread(() -> result[0] = nativeInstall(descriptor.getFd(),
                dataRoot.getAbsolutePath()), "halo-spv3-install");
            worker.start();
            long[] amounts = new long[2];
            while (worker.isAlive()) {
                try {
                    worker.join(250);
                } catch (InterruptedException e) {
                    nativeCancel();
                    Thread.currentThread().interrupt();
                }
                String file = nativeProgress(amounts);
                if (progress != null)
                    progress.show(file, amounts[0], amounts[1]);
            }
            return result[0];
        } catch (IOException | RuntimeException e) {
            return "The zip could not be read: " + e.getMessage();
        }
    }

    static void cancel() {
        if (load())
            nativeCancel();
    }

    private static native boolean nativeIsRelease(int descriptor);

    private static native String nativeInstall(int descriptor, String destination);

    private static native String nativeProgress(long[] amounts);

    private static native void nativeCancel();
}

package com.halo.decomp;

import android.opengl.EGL14;
import android.opengl.EGLConfig;
import android.opengl.EGLContext;
import android.opengl.EGLDisplay;
import android.opengl.EGLSurface;
import android.opengl.GLES20;
import android.util.Log;

import java.io.File;
import java.io.FileOutputStream;
import java.io.OutputStream;
import java.nio.charset.StandardCharsets;
import java.util.Locale;

/**
 * The first start's picture settings by the GPU: RESOLUTION
 * (display.resolution_limit) and ANTI-ALIASING (display.anti_aliasing)
 * for what the device's GPU draws well, chosen once, before the game has
 * ever run (no config.toml yet). Nothing changes for anyone who has played:
 * their config.toml is theirs. A GPU not in the table keeps the game's own
 * defaults (480 lines, no anti-aliasing).
 *
 *   Adreno 8xx, 740, 750 (Odin 2/3, Thor, Pocket 6, Nova):   1080, MSAA 2X
 *   Adreno 722 to 735, A32, A33 (Pocket Duo, AYANEO Pocket): 900, FXAA
 *   Adreno 640 to 699 (Pocket 5, Mini V2, Flip 2):           720, FXAA
 *   Mali-G6xx and G7xx (Dimensity 8300: RG477M, RG557):      720, FXAA
 *   Mali-G57 and the rest, PowerVR, older Adreno:            480, off (as now)
 *
 * Mali has no 2x MSAA, so it gets FXAA. The GPU's name comes from a tiny
 * OpenGL ES context (GL_RENDERER: "Adreno (TM) 740", "Mali-G57 MC2"), made
 * and thrown away here. The picks go to first_start_preset.txt, which the
 * game writes into config.toml as if the rows were set, then deletes
 * (port/android/native64/android64_handheld.c).
 */
final class GpuPresets {
    private static final String TAG = "chupathingyce";

    private GpuPresets() { }

    /** before the game's first start: the preset for this GPU, if it has one */
    static void firstStart(File dataRoot) {
        if (dataRoot == null || new File(dataRoot, "config.toml").exists() ||
            new File(dataRoot, "first_start_preset.txt").exists())
            return;
        String renderer = renderer();
        String[] preset = preset(renderer);
        Log.i(TAG, "first start: the GPU is " + (renderer != null ? "\"" + renderer + "\"" : "unknown") +
            (preset != null ? ", picture " + preset[0] + " lines, " + preset[1] : ", the game's defaults"));
        if (preset == null) return;
        File partial = new File(dataRoot, "first_start_preset.txt.tmp");
        try (OutputStream out = new FileOutputStream(partial)) {
            out.write(("display.resolution_limit " + preset[0] + "\ndisplay.anti_aliasing " + preset[1] + "\n")
                .getBytes(StandardCharsets.UTF_8));
        } catch (java.io.IOException e) {
            partial.delete();
            return;
        }
        if (!partial.renameTo(new File(dataRoot, "first_start_preset.txt"))) partial.delete();
    }

    /** {lines, anti-aliasing} for a GL_RENDERER, null for the game's defaults */
    static String[] preset(String renderer) {
        if (renderer == null) return null;
        String name = renderer.toLowerCase(Locale.ROOT);
        if (name.contains("adreno")) {
            String digits = name.replaceAll(".*adreno[^0-9a]*", "");
            if (digits.startsWith("a3") || digits.startsWith("a2")) return new String[] { "900", "fxaa" };
            int model = leadingNumber(digits);
            if (model >= 800 || model == 740 || model == 750) return new String[] { "1080", "msaa2x" };
            if (model >= 722 && model < 740) return new String[] { "900", "fxaa" };
            if (model >= 640 && model < 700) return new String[] { "720", "fxaa" };
            return null;
        }
        if (name.contains("mali-g")) {
            int model = leadingNumber(name.substring(name.indexOf("mali-g") + 6));
            if (model >= 600 && model < 1000) return new String[] { "720", "fxaa" };
            return null;
        }
        return null;
    }

    private static int leadingNumber(String text) {
        int value = 0, index = 0;
        while (index < text.length() && Character.isDigit(text.charAt(index)) && index < 4)
            value = value * 10 + (text.charAt(index++) - '0');
        return index > 0 ? value : -1;
    }

    /** GL_RENDERER from a throwaway OpenGL ES context, or null */
    private static String renderer() {
        EGLDisplay display = EGL14.eglGetDisplay(EGL14.EGL_DEFAULT_DISPLAY);
        if (display == EGL14.EGL_NO_DISPLAY) return null;
        int[] version = new int[2];
        if (!EGL14.eglInitialize(display, version, 0, version, 1)) return null;
        EGLContext context = EGL14.EGL_NO_CONTEXT;
        EGLSurface surface = EGL14.EGL_NO_SURFACE;
        try {
            int[] attributes = { EGL14.EGL_RENDERABLE_TYPE, EGL14.EGL_OPENGL_ES2_BIT,
                EGL14.EGL_SURFACE_TYPE, EGL14.EGL_PBUFFER_BIT, EGL14.EGL_NONE };
            EGLConfig[] configs = new EGLConfig[1];
            int[] count = new int[1];
            if (!EGL14.eglChooseConfig(display, attributes, 0, configs, 0, 1, count, 0) || count[0] < 1) return null;
            context = EGL14.eglCreateContext(display, configs[0], EGL14.EGL_NO_CONTEXT,
                new int[] { EGL14.EGL_CONTEXT_CLIENT_VERSION, 2, EGL14.EGL_NONE }, 0);
            surface = EGL14.eglCreatePbufferSurface(display, configs[0],
                new int[] { EGL14.EGL_WIDTH, 1, EGL14.EGL_HEIGHT, 1, EGL14.EGL_NONE }, 0);
            if (context == EGL14.EGL_NO_CONTEXT || surface == EGL14.EGL_NO_SURFACE ||
                !EGL14.eglMakeCurrent(display, surface, surface, context))
                return null;
            return GLES20.glGetString(GLES20.GL_RENDERER);
        } catch (RuntimeException e) {
            return null;
        } finally {
            EGL14.eglMakeCurrent(display, EGL14.EGL_NO_SURFACE, EGL14.EGL_NO_SURFACE, EGL14.EGL_NO_CONTEXT);
            if (surface != EGL14.EGL_NO_SURFACE) EGL14.eglDestroySurface(display, surface);
            if (context != EGL14.EGL_NO_CONTEXT) EGL14.eglDestroyContext(display, context);
            EGL14.eglTerminate(display);
        }
    }
}

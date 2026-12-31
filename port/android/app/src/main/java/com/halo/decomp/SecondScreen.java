package com.halo.decomp;

import android.app.AlertDialog;
import android.app.Presentation;
import android.content.Context;
import android.content.SharedPreferences;
import android.graphics.Bitmap;
import android.graphics.BitmapFactory;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.Paint;
import android.graphics.Path;
import android.graphics.RectF;
import android.graphics.Typeface;
import android.hardware.display.DisplayManager;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.util.Log;
import android.view.Display;
import android.view.View;
import android.view.WindowManager;

import org.json.JSONArray;
import org.json.JSONObject;

import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.FileOutputStream;
import java.io.InputStream;
import java.net.HttpURLConnection;
import java.net.URL;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.util.ArrayList;
import java.util.List;

/**
 * A second screen: a dual-screen handheld's other panel (the AYN Thor's
 * bottom screen, the Retroid Pocket Duo's, the AYANEO Pocket DS's,
 * Retroid's add-on), or any display Android offers for a presentation
 * (Display.FLAG_PRESENTATION, not private), shown with a Presentation that
 * never takes the focus, so the controller's keys stay with the game.
 *
 * What it shows is display.second_screen, which the game hands over five
 * times a second as lines of text (port/linux/game/second_screen.c): the
 * motion tracker, the scoreboard, the map (the site's overhead picture,
 * spawns and objectives, cached here; this player and the teammates), or
 * the chat. Off by default; the first time a second display is seen, the
 * game asks once which to show. While it is off the other screen is left
 * as it is.
 *
 * On the UI thread, but for update (the game's thread), which posts.
 */
final class SecondScreen implements DisplayManager.DisplayListener {
    private static final String TAG = "chupathingyce";
    /** the site's overhead pictures and their points (the stats site's map pages) */
    private static final String ART = "https://stats.chupathingy.org";

    private final HaloActivity activity;
    private final DisplayManager displays;
    private final Handler main = new Handler(Looper.getMainLooper());
    private Presentation presentation;
    private ScreenView view;
    /** the display to show on, null for none; the presentation is up only while there is something to show */
    private volatile Display display;

    SecondScreen(HaloActivity activity) {
        this.activity = activity;
        this.displays = (DisplayManager) activity.getSystemService(Context.DISPLAY_SERVICE);
    }

    /** looks for a display and shows on it (onStart) */
    void start() {
        if (displays == null) return;
        displays.registerDisplayListener(this, main);
        refresh();
    }

    /** takes the screen down (onStop) */
    void stop() {
        if (displays != null) displays.unregisterDisplayListener(this);
        display = null;
        dismiss();
    }

    /** whether there is a second screen to show on: the game's native code asks every two seconds */
    boolean isShown() { return display != null; }

    /**
     * the game's lines (second_screen.c), on the game's thread: the
     * presentation goes up with the first, and down with "mode off", so the
     * other screen is left alone while the setting is off
     */
    void update(String text) {
        final Snapshot snapshot = Snapshot.parse(text);
        main.post(() -> {
            if ("off".equals(snapshot.mode)) { dismiss(); return; }
            if (presentation == null) show();
            if (view != null) view.show(snapshot);
        });
    }

    @Override public void onDisplayAdded(int displayId) { refresh(); }
    @Override public void onDisplayRemoved(int displayId) { refresh(); }
    @Override public void onDisplayChanged(int displayId) { }

    /**
     * the display to show on: one with FLAG_PRESENTATION that isn't private
     * and isn't the game's; not "the first that is not display 0", since the
     * Thor's second panel is display 4 and the Pocket DS's game screen may
     * not be 0
     */
    private Display target() {
        int game = activity.getWindowManager().getDefaultDisplay().getDisplayId();
        for (Display display : displays.getDisplays(DisplayManager.DISPLAY_CATEGORY_PRESENTATION)) {
            int flags = display.getFlags();
            if (display.getDisplayId() != game && (flags & Display.FLAG_PRESENTATION) != 0 &&
                (flags & Display.FLAG_PRIVATE) == 0)
                return display;
        }
        return null;
    }

    private void refresh() {
        if (activity.isFinishing() || activity.isDestroyed()) return;
        Display found = target();
        Display before = display;
        if (found == null) {
            display = null;
            dismiss();
            return;
        }
        if (before != null && before.getDisplayId() == found.getDisplayId()) return;
        dismiss();
        display = found;
        Log.i(TAG, "second screen: display " + found.getDisplayId() + " \"" + found.getName() + "\" " +
            found.getMode().getPhysicalWidth() + "x" + found.getMode().getPhysicalHeight());
        offerOnce();
    }

    /** the presentation, on the display found */
    private void show() {
        Display on = display;
        if (on == null || activity.isFinishing() || activity.isDestroyed()) return;
        try {
            presentation = new Screen(activity, on);
            presentation.show();
            Log.i(TAG, "second screen: showing on display " + on.getDisplayId());
        } catch (WindowManager.InvalidDisplayException | IllegalStateException e) {
            Log.i(TAG, "second screen: could not show on display " + on.getDisplayId() + ": " + e.getMessage());
            presentation = null;
            view = null;
        }
    }

    private void dismiss() {
        if (presentation != null) {
            try { presentation.dismiss(); } catch (RuntimeException e) { /* (its display gone) */ }
            presentation = null;
            view = null;
        }
    }

    /** the first time a second display is seen: which to show there, asked once */
    private void offerOnce() {
        SharedPreferences preferences = activity.getSharedPreferences("second-screen", Context.MODE_PRIVATE);
        if (preferences.getBoolean("offered", false)) return;
        preferences.edit().putBoolean("offered", true).apply();
        final String[] values = { "tracker", "scoreboard", "map", "chat", "off" };
        final String[] names = { "Motion tracker", "Scoreboard", "Map", "Chat", "Nothing" };
        new AlertDialog.Builder(activity).setTitle("Second screen")
            .setItems(names, (dialog, which) -> HaloActivity.nativeSecondScreenChoose(values[which]))
            .setNegativeButton("Not now", null)
            .show();
    }

    /** the presentation: its window never takes the focus or touches */
    private final class Screen extends Presentation {
        Screen(Context context, Display display) { super(context, display); }

        @Override protected void onCreate(Bundle state) {
            super.onCreate(state);
            getWindow().addFlags(WindowManager.LayoutParams.FLAG_NOT_FOCUSABLE |
                WindowManager.LayoutParams.FLAG_NOT_TOUCHABLE | WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
            view = new ScreenView(getContext());
            setContentView(view);
        }
    }

    /* ---------- what the game said */

    static final class Snapshot {
        String mode = "off", game = "halo", map = "";
        boolean hasSelf;
        float x, y, yaw, range;
        int team;
        final List<float[]> blips = new ArrayList<>();
        final List<float[]> mates = new ArrayList<>();
        final List<String[]> players = new ArrayList<>();
        final List<String> chat = new ArrayList<>();
        long[] teams;

        static Snapshot parse(String text) {
            Snapshot snapshot = new Snapshot();
            if (text == null) return snapshot;
            for (String line : text.split("\n")) {
                int space = line.indexOf(' ');
                if (space < 0) continue;
                String kind = line.substring(0, space), rest = line.substring(space + 1);
                try {
                    String[] parts = rest.split(" ");
                    switch (kind) {
                    case "mode": snapshot.mode = rest; break;
                    case "game": snapshot.game = rest; break;
                    case "map": snapshot.map = rest; break;
                    case "self":
                        snapshot.x = Float.parseFloat(parts[0]); snapshot.y = Float.parseFloat(parts[1]);
                        snapshot.yaw = Float.parseFloat(parts[2]); snapshot.team = Integer.parseInt(parts[3]);
                        snapshot.hasSelf = true; break;
                    case "range": snapshot.range = Float.parseFloat(parts[0]); break;
                    case "blip":
                        snapshot.blips.add(new float[] { Float.parseFloat(parts[0]), Float.parseFloat(parts[1]),
                            Float.parseFloat(parts[2]) }); break;
                    case "mate":
                        snapshot.mates.add(new float[] { Float.parseFloat(parts[0]), Float.parseFloat(parts[1]) });
                        break;
                    case "teams": snapshot.teams = new long[] { Long.parseLong(parts[0]), Long.parseLong(parts[1]) };
                        break;
                    case "player": {
                        String[] fields = rest.split(" ", 6);
                        if (fields.length == 6) snapshot.players.add(fields);
                        break;
                    }
                    case "chat": snapshot.chat.add(rest); break;
                    default: break;
                    }
                } catch (RuntimeException e) {
                    // (a line cut short: left out)
                }
            }
            return snapshot;
        }
    }

    /* ---------- the drawing */

    private static final int[] TEAM_COLORS = { 0xFFD0453C, 0xFF3C78D0, 0xFF3CB050, 0xFFD0A03C,
        0xFF8C5CC8, 0xFFC86E3C, 0xFF5CC8C8, 0xFFC8C8C8 };

    final class ScreenView extends View {
        private final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final Paint text = new Paint(Paint.ANTI_ALIAS_FLAG);
        private Snapshot snapshot = new Snapshot();
        private MapArt art;

        ScreenView(Context context) {
            super(context);
            setBackgroundColor(Color.BLACK);
            text.setColor(0xFFE6E6E6);
            text.setTypeface(Typeface.create(Typeface.DEFAULT, Typeface.BOLD));
        }

        void show(Snapshot next) {
            snapshot = next;
            if ("map".equals(next.mode) && !next.map.isEmpty() &&
                (art == null || !art.key.equals(MapArt.key(next.game, next.map))))
                art = MapArt.load(getContext(), next.game, next.map, this::postInvalidate);
            invalidate();
        }

        @Override protected void onDraw(Canvas canvas) {
            Snapshot s = snapshot;
            switch (s.mode) {
            case "tracker": drawTracker(canvas, s); break;
            case "scoreboard": drawScoreboard(canvas, s); break;
            case "map": drawMap(canvas, s); break;
            case "chat": drawChat(canvas, s); break;
            default: break;
            }
        }

        /** the tracker: the player at the middle, facing up, its rings at a quarter of its range */
        private void drawTracker(Canvas canvas, Snapshot s) {
            float cx = getWidth() / 2f, cy = getHeight() / 2f, radius = Math.min(cx, cy) * 0.92f;
            paint.setStyle(Paint.Style.FILL);
            paint.setColor(0xFF0A1A24);
            canvas.drawCircle(cx, cy, radius, paint);
            paint.setStyle(Paint.Style.STROKE);
            paint.setStrokeWidth(Math.max(2, radius / 120));
            paint.setColor(0xFF2E6A8A);
            for (int ring = 1; ring <= 4; ring++) canvas.drawCircle(cx, cy, radius * ring / 4f, paint);
            canvas.drawLine(cx, cy - radius, cx, cy + radius, paint);
            canvas.drawLine(cx - radius, cy, cx + radius, cy, paint);
            if (!s.hasSelf || s.range <= 0) return;
            paint.setStyle(Paint.Style.FILL);
            float scale = radius / s.range;
            double cos = Math.cos(-s.yaw + Math.PI / 2), sin = Math.sin(-s.yaw + Math.PI / 2);
            for (float[] blip : s.blips) {
                // (world x and y turned so the player's facing is up)
                float bx = (float) (blip[1] * cos - blip[2] * sin), by = (float) (blip[1] * sin + blip[2] * cos);
                float px = cx + bx * scale, py = cy - by * scale;
                int type = (int) blip[0];
                paint.setColor(type == 1 || type == 3 ? 0xFFE03A2E : type == 4 ? 0xFF4AD0E0 : 0xFFF0D040);
                float size = radius / (type >= 2 && type <= 3 ? 14 : 22);
                if (type == 4) {
                    Path diamond = new Path();
                    diamond.moveTo(px, py - size); diamond.lineTo(px + size, py);
                    diamond.lineTo(px, py + size); diamond.lineTo(px - size, py); diamond.close();
                    canvas.drawPath(diamond, paint);
                } else canvas.drawCircle(px, py, size, paint);
            }
            paint.setColor(0xFFF0F0F0);
            Path arrow = new Path();
            float a = radius / 18;
            arrow.moveTo(cx, cy - a * 1.4f); arrow.lineTo(cx + a, cy + a); arrow.lineTo(cx - a, cy + a); arrow.close();
            canvas.drawPath(arrow, paint);
        }

        /** the players by score, a line each, the teams' scores above in a team game */
        private void drawScoreboard(Canvas canvas, Snapshot s) {
            float width = getWidth(), line = Math.max(24, Math.min(getHeight() / 12f, width / 16f));
            float y = line * 1.2f, margin = line * 0.5f;
            text.setTextSize(line * 0.62f);
            if (s.teams != null) {
                for (int team = 0; team < 2; team++) {
                    paint.setColor(TEAM_COLORS[team]);
                    float left = margin + team * (width - margin * 2) / 2f;
                    canvas.drawRect(left, y - line * 0.8f, left + (width - margin * 3) / 2f, y + line * 0.2f, paint);
                    text.setTextAlign(Paint.Align.CENTER);
                    canvas.drawText((team == 0 ? "RED  " : "BLUE  ") + s.teams[team],
                        left + (width - margin * 3) / 4f, y - line * 0.12f, text);
                }
                y += line * 1.3f;
            }
            List<String[]> players = new ArrayList<>(s.players);
            players.sort((p, q) -> Long.compare(parse(q[1]), parse(p[1])));
            for (String[] player : players) {
                if (y > getHeight() - margin) break;
                int team = (int) parse(player[0]);
                boolean mine = "1".equals(player[4]);
                paint.setColor(mine ? 0x40FFFFFF : 0x18FFFFFF);
                canvas.drawRect(margin, y - line * 0.78f, width - margin, y + line * 0.18f, paint);
                if (s.teams != null && team >= 0) {
                    paint.setColor(TEAM_COLORS[team % TEAM_COLORS.length]);
                    canvas.drawRect(margin, y - line * 0.78f, margin + line * 0.2f, y + line * 0.18f, paint);
                }
                text.setTextAlign(Paint.Align.LEFT);
                canvas.drawText(player[5], margin + line * 0.4f, y - line * 0.12f, text);
                text.setTextAlign(Paint.Align.RIGHT);
                canvas.drawText(player[1] + "    " + player[2] + " / " + player[3], width - margin * 1.6f,
                    y - line * 0.12f, text);
                y += line;
            }
        }

        private long parse(String number) {
            try { return Long.parseLong(number); } catch (RuntimeException e) { return 0; }
        }

        /** the overhead picture, its spawns and flags, the objectives, the team and the player */
        private void drawMap(Canvas canvas, Snapshot s) {
            MapArt map = art;
            if (map == null || map.bounds == null) {
                drawTracker(canvas, s);
                return;
            }
            float[] b = map.bounds;
            float worldW = b[1] - b[0], worldH = b[3] - b[2];
            float scale = Math.min(getWidth() / worldW, getHeight() / worldH);
            float left = (getWidth() - worldW * scale) / 2f, top = (getHeight() - worldH * scale) / 2f;
            RectF area = new RectF(left, top, left + worldW * scale, top + worldH * scale);
            if (map.picture != null) canvas.drawBitmap(map.picture, null, area, paint);
            else {
                paint.setColor(0xFF10202A);
                canvas.drawRect(area, paint);
            }
            float dot = Math.max(3, Math.min(getWidth(), getHeight()) / 120f);
            paint.setStyle(Paint.Style.FILL);
            paint.setColor(0x90FFFFFF);
            for (float[] spawn : map.spawns) canvas.drawCircle(px(spawn[0], b, left, scale), py(spawn[1], b, top, scale), dot, paint);
            for (float[] flag : map.flags) {
                paint.setColor(TEAM_COLORS[(int) flag[2] & 1]);
                float fx = px(flag[0], b, left, scale), fy = py(flag[1], b, top, scale);
                canvas.drawRect(fx - dot * 2, fy - dot * 2, fx + dot * 2, fy + dot * 2, paint);
            }
            if (!s.hasSelf) return;
            paint.setColor(0xFF4AD0E0);
            for (float[] blip : s.blips) {
                if ((int) blip[0] != 4) continue;
                canvas.drawCircle(px(s.x + blip[1], b, left, scale), py(s.y + blip[2], b, top, scale), dot * 2.2f, paint);
            }
            paint.setColor(TEAM_COLORS[Math.max(0, s.team) % TEAM_COLORS.length]);
            for (float[] mate : s.mates) canvas.drawCircle(px(mate[0], b, left, scale), py(mate[1], b, top, scale), dot * 2, paint);
            float sx = px(s.x, b, left, scale), sy = py(s.y, b, top, scale), a = dot * 3;
            // (the picture's y runs down the screen: the player's facing turned to match)
            double angle = -s.yaw;
            Path arrow = new Path();
            arrow.moveTo(sx + (float) Math.cos(angle) * a * 1.5f, sy + (float) Math.sin(angle) * a * 1.5f);
            arrow.lineTo(sx + (float) Math.cos(angle + 2.5) * a, sy + (float) Math.sin(angle + 2.5) * a);
            arrow.lineTo(sx + (float) Math.cos(angle - 2.5) * a, sy + (float) Math.sin(angle - 2.5) * a);
            arrow.close();
            paint.setColor(0xFFFFFFFF);
            canvas.drawPath(arrow, paint);
        }

        private float px(float x, float[] b, float left, float scale) { return left + (x - b[0]) * scale; }
        private float py(float y, float[] b, float top, float scale) { return top + (b[3] - y) * scale; }

        /** the chat's last lines, the newest at the bottom, wrapped */
        private void drawChat(Canvas canvas, Snapshot s) {
            float line = Math.max(22, Math.min(getHeight() / 12f, getWidth() / 22f)), margin = line * 0.5f;
            text.setTextSize(line * 0.62f);
            text.setTextAlign(Paint.Align.LEFT);
            List<String> wrapped = new ArrayList<>();
            float room = getWidth() - margin * 2;
            for (String message : s.chat) {
                String rest = message;
                while (!rest.isEmpty()) {
                    int count = text.breakText(rest, true, room, null);
                    if (count <= 0) break;
                    int cut = count < rest.length() ? Math.max(rest.lastIndexOf(' ', count), 1) : count;
                    if (cut <= 1 && count < rest.length()) cut = count;
                    wrapped.add(rest.substring(0, cut).trim());
                    rest = rest.substring(cut).trim();
                }
            }
            float y = getHeight() - margin;
            for (int index = wrapped.size() - 1; index >= 0 && y > line; index--) {
                canvas.drawText(wrapped.get(index), margin, y, text);
                y -= line;
            }
        }
    }

    /* ---------- the map's picture and points, from the site, cached */

    static final class MapArt {
        final String key;
        /** {x0, x1, y0, y1}, the picture's corners in world units; null until known */
        volatile float[] bounds;
        volatile Bitmap picture;
        final List<float[]> spawns = new ArrayList<>();
        /** the CTF flags, {x, y, team} */
        final List<float[]> flags = new ArrayList<>();

        private MapArt(String key) { this.key = key; }

        static String key(String game, String map) {
            return ("halo2".equals(game) ? "halo2/" : "halo3".equals(game) ? "halo3/" : "") + map;
        }

        static MapArt load(Context context, String game, String map, Runnable loaded) {
            final MapArt art = new MapArt(key(game, map));
            final File cache = new File(context.getCacheDir(), "overhead");
            new Thread(() -> {
                try {
                    cache.mkdirs();
                    JSONObject all = new JSONObject(new String(fetch(cache, "map_bounds.json", ART + "/static/map_bounds.json",
                        7L * 24 * 3600 * 1000), StandardCharsets.UTF_8));
                    String key = all.has(art.key) ? art.key : all.has("ce/" + map) ? "ce/" + map : null;
                    if (key == null) {
                        Log.i(TAG, "second screen: no overhead picture for " + art.key);
                        return;
                    }
                    JSONObject bounds = all.getJSONObject(key);
                    JSONArray x = bounds.getJSONArray("x"), y = bounds.getJSONArray("y");
                    String file = key.replace('/', '_');
                    try {
                        JSONObject points = new JSONObject(new String(fetch(cache, file + ".json",
                            ART + "/art/overhead/" + key + ".json", 0), StandardCharsets.UTF_8));
                        JSONArray spawns = points.optJSONArray("spawns"), flags = points.optJSONArray("flags");
                        for (int index = 0; spawns != null && index < spawns.length(); index++) {
                            JSONArray spawn = spawns.getJSONArray(index);
                            art.spawns.add(new float[] { (float) spawn.getDouble(0), (float) spawn.getDouble(1) });
                        }
                        for (int index = 0; flags != null && index < flags.length(); index++) {
                            JSONArray flag = flags.getJSONArray(index);
                            // (the CTF flags: the hills, races and teleporters
                            // are other game types' and would bury the map)
                            if (!"ctf_flag".equals(flag.optString(3))) continue;
                            art.flags.add(new float[] { (float) flag.getDouble(0), (float) flag.getDouble(1),
                                (float) flag.optInt(4, 0) });
                        }
                    } catch (Exception e) {
                        Log.i(TAG, "second screen: no points for " + key + ": " + e.getMessage());
                    }
                    byte[] png = fetch(cache, file + ".png", ART + "/art/overhead/" + key + ".png", 0);
                    BitmapFactory.Options size = new BitmapFactory.Options();
                    size.inJustDecodeBounds = true;
                    BitmapFactory.decodeByteArray(png, 0, png.length, size);
                    BitmapFactory.Options options = new BitmapFactory.Options();
                    options.inSampleSize = 1;
                    while (Math.max(size.outWidth, size.outHeight) / options.inSampleSize > 1600) options.inSampleSize *= 2;
                    art.picture = BitmapFactory.decodeByteArray(png, 0, png.length, options);
                    art.bounds = new float[] { (float) x.getDouble(0), (float) x.getDouble(1),
                        (float) y.getDouble(0), (float) y.getDouble(1) };
                    Log.i(TAG, "second screen: overhead picture for " + key);
                } catch (Exception e) {
                    Log.i(TAG, "second screen: overhead picture for " + art.key + " not loaded: " + e.getMessage());
                }
                loaded.run();
            }, "second-screen-art").start();
            return art;
        }

        /** a file from the cache, or the site's (kept for next time); maxAge 0: kept for good */
        private static byte[] fetch(File cache, String name, String address, long maxAge) throws Exception {
            File file = new File(cache, name);
            if (file.isFile() && (maxAge == 0 || System.currentTimeMillis() - file.lastModified() < maxAge))
                return Files.readAllBytes(file.toPath());
            HttpURLConnection connection = (HttpURLConnection) new URL(address).openConnection();
            connection.setConnectTimeout(10000);
            connection.setReadTimeout(20000);
            try (InputStream input = connection.getInputStream()) {
                if (connection.getResponseCode() != 200) throw new java.io.IOException("HTTP " + connection.getResponseCode());
                ByteArrayOutputStream bytes = new ByteArrayOutputStream();
                byte[] buffer = new byte[65536];
                int count;
                while ((count = input.read(buffer)) > 0) {
                    if (bytes.size() + count > 32 * 1024 * 1024) throw new java.io.IOException("too large");
                    bytes.write(buffer, 0, count);
                }
                File part = new File(cache, name + ".part");
                try (FileOutputStream output = new FileOutputStream(part)) { output.write(bytes.toByteArray()); }
                if (!part.renameTo(file)) part.delete();
                return bytes.toByteArray();
            } finally {
                connection.disconnect();
            }
        }
    }
}

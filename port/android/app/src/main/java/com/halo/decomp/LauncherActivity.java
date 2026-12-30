package com.halo.decomp;

import android.app.Activity;
import android.app.ActivityManager;
import android.app.AlertDialog;
import android.content.Intent;
import android.content.pm.ShortcutInfo;
import android.content.pm.ShortcutManager;
import android.graphics.drawable.Icon;
import android.graphics.Color;
import android.net.Uri;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.os.ParcelFileDescriptor;
import android.provider.Settings;
import android.util.TypedValue;
import android.view.Gravity;
import android.view.View;
import android.widget.Button;
import android.widget.LinearLayout;
import android.widget.ProgressBar;
import android.widget.TextView;

import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.OutputStream;
import java.nio.channels.FileChannel;
import java.util.ArrayList;
import java.util.Collections;
import java.util.List;
import java.util.Locale;

/**
 * Starts the game once its data is in place.
 *
 * The game reads the Xbox game data (the folder holding assets_halo/maps/) from the
 * app's external files directory,
 * /sdcard/Android/data/dev.horrible.chupathingyce/files.
 * If it is missing, this screen lets the player pick an Xbox disc image of
 * the game (.xiso or .iso, any version) with the system file picker, and
 * copies its maps folder there (XisoExtractor), as the desktop games do; or
 * pick the maps folder's files themselves, or a .zip of them (MapImporter);
 * or push the maps folder with adb.
 *
 * Before the game starts, when config.toml turns the Vulkan renderer's Turnip
 * driver on (display.vk_driver = "auto") on an Adreno whose data folder lacks
 * it, the driver for its series is downloaded (Updater.driverDownload), its
 * progress on screen. A failed download does not stop the game, and "Skip"
 * starts it at once.
 */
public class LauncherActivity extends Activity {
    private static final int PICK_IMAGE = 1;
    /** the import's name, on the icon's shortcut and in the touch controls' Options (MapImporter takes all three) */
    static final String IMPORT_LABEL = "Import maps, SPV3, Lua";

    private File dataRoot;
    private TextView status;
    private ProgressBar progress;
    private Button pick;
    private Button pickMaps;
    private final Handler handler = new Handler(Looper.getMainLooper());

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        dataRoot = getExternalFilesDir(null);
        // created by the app, so that files pushed into it with adb stay
        // readable (a directory adb creates there belongs to the shell user)
        if (dataRoot != null && !new File(dataRoot, "maps").isDirectory())
            new File(dataRoot, "assets_halo/maps").mkdirs();
        passOnHardwareId();
        // (the picture for this GPU, before the first start ever)
        GpuPresets.firstStart(dataRoot);
        passOnInvite(getIntent());
        addImportShortcut();
        if (haveData()) {
            startGameAfterDriver();
            return;
        }
        buildInterface();
    }

    /**
     * An internet play invite link the app was opened with: the game
     * (port/linux/src/p2p.c) picks it up from join_link.txt, whether it is
     * starting now or already running.
     */
    private void passOnInvite(Intent intent) {
        if (intent == null || !Intent.ACTION_VIEW.equals(intent.getAction()) || intent.getData() == null
            || dataRoot == null)
            return;
        // written whole under another name, then renamed: the game never
        // reads it half written
        File partial = new File(dataRoot, "join_link.txt.tmp");
        try (OutputStream out = new FileOutputStream(partial)) {
            out.write(intent.getData().toString().getBytes("UTF-8"));
        } catch (java.io.IOException e) {
            // the link is lost; the player can copy it instead
            partial.delete();
            return;
        }
        if (!partial.renameTo(new File(dataRoot, "join_link.txt")))
            partial.delete();
    }

    /**
     * This device's ANDROID_ID (the app's own: one per app signing key and
     * user, until a factory reset), which native code cannot read: the game
     * (port/linux/src/p2p.c) hashes it from hardware_id.txt into the
     * hardware id a host it joins is told.
     */
    private void passOnHardwareId() {
        String id;

        if (dataRoot == null)
            return;
        try {
            id = Settings.Secure.getString(getContentResolver(), Settings.Secure.ANDROID_ID);
        } catch (RuntimeException e) {
            return;
        }
        if (id == null || id.isEmpty())
            return;
        File partial = new File(dataRoot, "hardware_id.txt.tmp");
        try (OutputStream out = new FileOutputStream(partial)) {
            out.write(id.getBytes("UTF-8"));
        } catch (java.io.IOException e) {
            partial.delete();
            return;
        }
        if (!partial.renameTo(new File(dataRoot, "hardware_id.txt")))
            partial.delete();
    }

    /**
     * "Import maps, SPV3, Lua" on the launcher icon (a long press): Halo PC
     * and Xbox maps, SPV3's release zip and Chimera Lua scripts from the
     * system's file picker (MapImportActivity), for players whose file
     * manager cannot open the app's folder.
     */
    private void addImportShortcut() {
        try {
            ShortcutManager shortcuts = getSystemService(ShortcutManager.class);
            if (shortcuts == null)
                return;
            Intent intent = new Intent(this, MapImportActivity.class).setAction(Intent.ACTION_VIEW);
            ShortcutInfo shortcut = new ShortcutInfo.Builder(this, "import-maps")
                .setShortLabel("Import")
                .setLongLabel(IMPORT_LABEL)
                .setIcon(Icon.createWithResource(this, R.mipmap.ic_launcher))
                .setIntent(intent)
                .build();
            shortcuts.setDynamicShortcuts(Collections.singletonList(shortcut));
        } catch (RuntimeException e) {
            // (a launcher without shortcuts: the touch controls' Options has the import)
        }
    }

    /**
     * Whether the game can start: with Halo's Xbox maps, or with only Halo 2's
     * or Halo 3's files and a bloodgulch.map for their kit (MCC's from Steam
     * will do), as on a computer: those modes never load Halo's ui.map
     * (sdl_platform.c's data_check_maps)
     */
    private boolean haveData() {
        return canStart(dataRoot);
    }

    static boolean canStart(File dataRoot) {
        return haveXboxMaps(dataRoot) || (dataRoot != null && !Halo2Files.modes(dataRoot).isEmpty()
            && Halo2Files.kitMapPresent(dataRoot));
    }

    private boolean haveXboxMaps() {
        return haveXboxMaps(dataRoot);
    }

    /** whether Halo's own Xbox maps are in: assets_halo/maps, or maps as before 0.9.3 (the game moves it) */
    static boolean haveXboxMaps(File dataRoot) {
        return dataRoot != null && (new File(dataRoot, "assets_halo/maps/ui.map").isFile()
            || new File(dataRoot, "maps/ui.map").isFile());
    }

    /**
     * The running game brought to the front, if there is one: its process
     * (HaloActivity's, ":game") is alive. HaloActivity is the only one of its
     * kind (singleInstance) and its process ends with it, so starting it
     * again shows the one that is running, as it is. Its task can't be asked
     * for instead: Android hides it from the app's own task list once this
     * screen's task is there.
     */
    private boolean resumeRunningGame() {
        try {
            ActivityManager manager = getSystemService(ActivityManager.class);
            List<ActivityManager.RunningAppProcessInfo> processes = manager.getRunningAppProcesses();
            if (processes == null)
                return false;
            for (ActivityManager.RunningAppProcessInfo process : processes) {
                if ((getPackageName() + ":game").equals(process.processName)) {
                    startActivity(new Intent(this, HaloActivity.class));
                    return true;
                }
            }
        } catch (RuntimeException e) {
            // (no answer from the system: the start as before)
        }
        return false;
    }

    private boolean gameStarted;

    private void startGame() {
        if (gameStarted)
            return;
        gameStarted = true;
        // (the game is up already, left with Home and come back to by the
        // icon or a link: back to it as it is. The list would be a lie
        // there: a pick can't change the game that is running)
        if (resumeRunningGame()) {
            finish();
            return;
        }
        // (with a mode installed beside Halo, the ways to play, as the setup
        // screen asks on a computer: the game takes the one picked for this run)
        List<String[]> modes = modes();
        // (only Halo 2's or Halo 3's files: Halo itself still listed, saying it needs its Xbox maps)
        boolean xboxMaps = haveXboxMaps();
        if (modes.size() > 1 || !xboxMaps) {
            String[] names = new String[modes.size()];
            for (int index = 0; index < names.length; index++)
                names[index] = modes.get(index)[1];
            if (!xboxMaps)
                names[0] += " - Xbox maps needed";
            // (Halo 2 and Halo 3 need Halo's bloodgulch.map, as the setup
            // screen's PLAY says on a computer: their picks say so here too)
            boolean kitMap = Halo2Files.kitMapPresent(dataRoot);
            for (int index = 0; index < names.length; index++) {
                if (!kitMap && Halo2Files.isMode(modes.get(index)[0]))
                    names[index] += " - bloodgulch.map needed";
            }
            new AlertDialog.Builder(this).setTitle("Play")
                .setItems(names, (dialog, which) -> {
                    String mode = modes.get(which)[0];
                    if (!xboxMaps && !Halo2Files.isMode(mode))
                        xboxMapsNeeded();
                    else if (!kitMap && Halo2Files.isMode(mode))
                        kitMapNeeded();
                    else
                        startGame(mode);
                })
                .setOnCancelListener(dialog -> finish())
                .show();
            return;
        }
        startGame(null);
    }

    /** Halo picked with only Halo 2's or Halo 3's files: what it needs, then the list again */
    private void xboxMapsNeeded() {
        new AlertDialog.Builder(this).setTitle("Xbox maps needed")
            .setMessage("Halo needs the maps from your Halo Xbox disc (or Halo PC), with their ui.map. "
                + "MCC's Halo CE files can't start it. Import them, then pick it again. "
                + "Halo 2 and Halo 3 play without them.")
            .setPositiveButton("OK", (dialog, which) -> {
                gameStarted = false;
                startGame();
            })
            .setOnCancelListener(dialog -> {
                gameStarted = false;
                startGame();
            })
            .show();
    }

    /** Halo 2 or Halo 3 picked without Halo's bloodgulch.map: what to import, then the list again */
    private void kitMapNeeded() {
        new AlertDialog.Builder(this).setTitle("bloodgulch.map needed")
            .setMessage("Halo 2 and Halo 3 also need Halo's bloodgulch.map. Import your Halo maps with it, "
                + "then pick them again.")
            .setPositiveButton("OK", (dialog, which) -> {
                gameStarted = false;
                startGame();
            })
            .setOnCancelListener(dialog -> {
                gameStarted = false;
                startGame();
            })
            .show();
    }

    /**
     * The ways to play this data folder has, as the setup screen lists them on
     * a computer (port/common/ui/host/launcher.c's modes_find): Halo, then each
     * pack folder in assets_halo (or maps_&lt;pack&gt; beside it, as before 0.9.3)
     * with its own menus: a ui.map (Halo CE+ Xbox and other Xbox map packs),
     * or a ui.yelo (SPV3 and other OpenSauce mods); then Stubbs the Zombie
     * with the player's own copy; then Halo 2's and Halo 3's sets of maps
     * (Halo2Files). Each is { id for --mode, name }.
     */
    private List<String[]> modes() {
        List<String[]> modes = new ArrayList<>();
        modes.add(new String[] { "vanilla", "Halo" });
        if (dataRoot == null)
            return modes;
        List<File> folders = new ArrayList<>();
        File[] packs = new File(dataRoot, "assets_halo").listFiles();
        if (packs != null)
            Collections.addAll(folders, packs);
        File[] old = dataRoot.listFiles();
        if (old != null) {
            for (File folder : old) {
                if (folder.getName().toLowerCase(Locale.ROOT).startsWith("maps_"))
                    folders.add(folder);
            }
        }
        Collections.sort(folders, (a, b) -> packName(a).compareTo(packName(b)));
        for (File folder : folders) {
            String name = packName(folder);
            // (not a pack: Halo's own folders, the other games' maps, and
            // OpenSauce maps without menus)
            if (!folder.isDirectory() || !name.matches("[a-z0-9+]{1,8}") || name.equals("maps") || name.equals("bink")
                || name.equals("ce") || name.equals("pc") || name.equals("md") || name.equals("mcc")
                || name.equals("os") || name.equals("ark") || name.equals("stubbs"))
                continue;
            String id = name.equals("ceplus") || name.equals("ce+") ? "cex" : name;
            if (!id.matches("[a-z0-9_]{1,16}") || hasMode(modes, id))
                continue;
            String shown = folder.getName().replaceFirst("(?i)^maps_", "");
            if (new File(folder, "ui.yelo").isFile())
                modes.add(new String[] { id, id.equals("spv3") ? "SPV3" : shown });
            else if (new File(folder, "ui.map").isFile())
                modes.add(new String[] { id, id.equals("cex") ? "Halo CE+ Xbox" : shown });
        }
        if (new File(dataRoot, "assets_stubbs/maps/ui.map").isFile()
            || new File(dataRoot, "maps_stubbs/ui.map").isFile())
            modes.add(new String[] { "stubbs", "Stubbs the Zombie (Beta)" });
        // (Halo 2's and Halo 3's maps, by set: Project Ark's modes)
        modes.addAll(Halo2Files.modes(dataRoot));
        return modes;
    }

    /** a pack folder's name, as the game names its mode: assets_halo/cex or maps_cex is cex */
    private static String packName(File folder) {
        return folder.getName().toLowerCase(Locale.ROOT).replaceFirst("^maps_", "");
    }

    private static boolean hasMode(List<String[]> modes, String id) {
        for (String[] mode : modes) {
            if (mode[0].equals(id))
                return true;
        }
        return false;
    }

    private void startGame(String mode) {
        Intent intent = new Intent(this, HaloActivity.class);
        if (mode != null)
            intent.putExtra(HaloActivity.EXTRA_MODE, mode);
        startActivity(intent);
        finish();
    }

    /* ---------- the Vulkan driver, before the game */

    private boolean driverStarted;

    /** the game started once this phone's driver is downloaded, when it has one and lacks it */
    private void startGameAfterDriver() {
        if (driverStarted)
            return;
        driverStarted = true;
        File store = Updater.driverStore(this);

        if (!Updater.driverWanted(dataRoot) || Updater.driverReady(store)) {
            startGame();
            return;
        }
        new Thread(() -> {
            Updater.Choice choice = Updater.driverChoose(store);

            if (choice == null || choice.driver == null || Updater.driverPresent(store, choice.driver)) {
                handler.post(this::startGame);
                return;
            }
            handler.post(() -> buildDriverInterface(choice));
            try {
                Updater.driverDownload(store, choice.driver, choice.gpu, (received, total) -> report(
                    "Downloading the driver... (" + (received >> 10) + " of " + (total >> 10) + " KB)",
                    total > 0 ? (int) (received * 1000 / total) : 0));
                handler.post(this::startGame);
            } catch (Exception exception) {
                report("The driver could not be downloaded: " + exception.getMessage()
                    + "\nStarting the game. The download is tried again at the next start.", -1);
                handler.postDelayed(this::startGame, 3000);
            }
        }, "driver download").start();
    }

    private void buildDriverInterface(Updater.Choice choice) {
        if (gameStarted)
            return;
        LinearLayout layout = new LinearLayout(this);
        layout.setOrientation(LinearLayout.VERTICAL);
        layout.setGravity(Gravity.CENTER);
        layout.setPadding(dp(48), dp(24), dp(48), dp(24));
        layout.setBackgroundColor(Color.rgb(12, 16, 20));

        TextView title = new TextView(this);
        title.setText("Downloading the Vulkan driver");
        title.setTextColor(Color.WHITE);
        title.setTextSize(TypedValue.COMPLEX_UNIT_SP, 24);
        title.setGravity(Gravity.CENTER);
        layout.addView(title);

        TextView message = new TextView(this);
        message.setText("Downloading a graphics driver, about "
            + ((choice.driver.size + (1 << 19)) >> 20) + " MB.");
        message.setTextColor(Color.rgb(200, 205, 210));
        message.setTextSize(TypedValue.COMPLEX_UNIT_SP, 15);
        message.setGravity(Gravity.CENTER);
        message.setPadding(0, dp(16), 0, dp(16));
        layout.addView(message);

        progress = new ProgressBar(this, null, android.R.attr.progressBarStyleHorizontal);
        progress.setMax(1000);
        LinearLayout.LayoutParams progressLayout = new LinearLayout.LayoutParams(dp(480),
            LinearLayout.LayoutParams.WRAP_CONTENT);
        progressLayout.topMargin = dp(16);
        layout.addView(progress, progressLayout);

        status = new TextView(this);
        status.setText("Connecting...");
        status.setTextColor(Color.rgb(160, 200, 160));
        status.setGravity(Gravity.CENTER);
        status.setPadding(0, dp(8), 0, dp(16));
        layout.addView(status);

        // (the download goes on; the game starting first uses the phone's driver for this run)
        Button skip = new Button(this);
        skip.setText("Skip");
        skip.setOnClickListener(v -> startGame());
        layout.addView(skip, new LinearLayout.LayoutParams(LinearLayout.LayoutParams.WRAP_CONTENT,
            LinearLayout.LayoutParams.WRAP_CONTENT));

        setContentView(layout);
        skip.requestFocus();
    }

    private int dp(float value) {
        return (int) TypedValue.applyDimension(TypedValue.COMPLEX_UNIT_DIP, value,
            getResources().getDisplayMetrics());
    }

    private void buildInterface() {
        LinearLayout layout = new LinearLayout(this);
        layout.setOrientation(LinearLayout.VERTICAL);
        layout.setGravity(Gravity.CENTER);
        layout.setPadding(dp(48), dp(24), dp(48), dp(24));
        layout.setBackgroundColor(Color.rgb(12, 16, 20));

        TextView title = new TextView(this);
        title.setText("Add your Halo maps");
        title.setTextColor(Color.WHITE);
        title.setTextSize(TypedValue.COMPLEX_UNIT_SP, 24);
        title.setGravity(Gravity.CENTER);
        layout.addView(title);

        TextView message = new TextView(this);
        message.setText("Choose an Xbox disc image of Halo: Combat Evolved, or the .map files from its maps folder.");
        message.setTextColor(Color.rgb(200, 205, 210));
        message.setTextSize(TypedValue.COMPLEX_UNIT_SP, 15);
        message.setGravity(Gravity.CENTER);
        message.setPadding(0, dp(16), 0, dp(16));
        layout.addView(message);

        pick = new Button(this);
        pick.setText("Choose disc image");
        pick.setOnClickListener(v -> {
            // (disc images have no MIME type of their own: any file, checked
            // when it is read)
            Intent intent = new Intent(Intent.ACTION_OPEN_DOCUMENT);
            intent.addCategory(Intent.CATEGORY_OPENABLE);
            intent.setType("*/*");
            startActivityForResult(intent, PICK_IMAGE);
        });
        layout.addView(pick, new LinearLayout.LayoutParams(LinearLayout.LayoutParams.WRAP_CONTENT,
            LinearLayout.LayoutParams.WRAP_CONTENT));

        // (the maps folder's files, or a .zip of them: MapImporter puts each
        // Xbox map in assets_halo/maps, as the disc image's go)
        pickMaps = new Button(this);
        pickMaps.setText("Choose maps");
        pickMaps.setOnClickListener(v -> MapImporter.choose(this, null));
        LinearLayout.LayoutParams mapsLayout = new LinearLayout.LayoutParams(LinearLayout.LayoutParams.WRAP_CONTENT,
            LinearLayout.LayoutParams.WRAP_CONTENT);
        mapsLayout.topMargin = dp(8);
        layout.addView(pickMaps, mapsLayout);

        progress = new ProgressBar(this, null, android.R.attr.progressBarStyleHorizontal);
        progress.setMax(1000);
        progress.setVisibility(View.GONE);
        LinearLayout.LayoutParams progressLayout = new LinearLayout.LayoutParams(dp(480),
            LinearLayout.LayoutParams.WRAP_CONTENT);
        progressLayout.topMargin = dp(16);
        layout.addView(progress, progressLayout);

        status = new TextView(this);
        status.setTextColor(Color.rgb(160, 200, 160));
        status.setGravity(Gravity.CENTER);
        status.setPadding(0, dp(8), 0, 0);
        layout.addView(status);

        setContentView(layout);
        pick.requestFocus();
    }

    @Override
    protected void onResume() {
        super.onResume();
        // data pushed with adb while this screen was open
        if (pick != null && pick.isEnabled() && haveData())
            startGameAfterDriver();
    }

    @Override
    protected void onActivityResult(int requestCode, int resultCode, Intent data) {
        super.onActivityResult(requestCode, resultCode, data);
        if (MapImporter.isRequest(requestCode)) {
            // (the buttons off while it copies: onResume starts the game
            // only once it is done)
            pick.setEnabled(false);
            pickMaps.setEnabled(false);
            MapImporter.handleResult(this, resultCode, data, () -> {
                pick.setEnabled(true);
                pickMaps.setEnabled(true);
                if (haveData()) {
                    startGameAfterDriver();
                } else if (status != null && resultCode == RESULT_OK) {
                    status.setText("The game still needs Halo's Xbox maps (with ui.map), or Halo 2's or Halo 3's "
                        + "files with a bloodgulch.map.");
                }
            });
            return;
        }
        if (requestCode != PICK_IMAGE || resultCode != RESULT_OK || data == null || data.getData() == null)
            return;
        Uri image = data.getData();
        pick.setEnabled(false);
        pickMaps.setEnabled(false);
        progress.setVisibility(View.VISIBLE);
        status.setText("Reading the disc image...");
        new Thread(() -> importImage(image)).start();
    }

    private void report(String text, int permille) {
        handler.post(() -> {
            if (status != null)
                status.setText(text);
            if (permille >= 0 && progress != null)
                progress.setProgress(permille);
        });
    }

    private void fail(String text) {
        handler.post(() -> {
            status.setText(text);
            progress.setVisibility(View.GONE);
            pick.setEnabled(true);
            pickMaps.setEnabled(true);
            pick.requestFocus();
        });
    }

    private void importImage(Uri image) {
        try (ParcelFileDescriptor descriptor = getContentResolver().openFileDescriptor(image, "r")) {
            if (descriptor == null)
                throw new java.io.IOException("the file could not be opened");
            try (FileInputStream in = new FileInputStream(descriptor.getFileDescriptor())) {
                FileChannel channel = in.getChannel();

                int game = XisoExtractor.extractDisc(channel, dataRoot, (file, done, total) ->
                    report("Extracting maps/" + file + " (" + (done >> 20) + " of " + (total >> 20) + " MB)",
                        total > 0 ? (int) (done * 1000 / total) : 0));
                handler.post(() -> {
                    if (haveData()) {
                        startGameAfterDriver();
                    } else if (game != XisoExtractor.GAME_HALO) {
                        // (Halo 2's and Halo 3's modes play on Halo's own data)
                        fail((game == XisoExtractor.GAME_HALO3 ? "Halo 3" : "Halo 2")
                            + "'s maps are in. It also needs Halo's bloodgulch.map: choose Halo's disc image or "
                            + "its map files.");
                    } else {
                        fail("The extraction finished but assets_halo/maps/ui.map is missing.");
                    }
                });
            }
        } catch (XisoExtractor.ExtractException exception) {
            fail(exception.getMessage());
        } catch (Exception exception) {
            fail("Extracting failed: " + exception.getMessage());
        }
    }
}

package com.halo.decomp;

import android.app.Activity;
import android.app.AlertDialog;
import android.content.ClipData;
import android.content.Intent;
import android.database.Cursor;
import android.net.Uri;
import android.os.Handler;
import android.os.Looper;
import android.os.ParcelFileDescriptor;
import android.provider.DocumentsContract;
import android.provider.OpenableColumns;
import android.view.WindowManager;
import android.widget.TextView;

import java.io.BufferedInputStream;
import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.io.RandomAccessFile;
import java.nio.charset.StandardCharsets;
import java.util.ArrayList;
import java.util.HashMap;
import java.util.List;
import java.util.Locale;
import java.util.Map;
import java.util.zip.ZipEntry;
import java.util.zip.ZipInputStream;

/**
 * Imports maps the player picks with the system's file picker (no storage
 * permission): .map files, or .zip archives of them. On recent Android
 * versions file managers cannot open the app's folder, so this is how maps
 * get in without a computer.
 *
 * Each map goes in its family's folder in assets_halo (map_families.c,
 * game_assets.h), by its header: a Custom Edition map (cache version 609) in
 * assets_halo/ce; a Halo PC 1.0 map (version 7) in assets_halo/md if it is
 * named as HaloMD's are (<name>_<number>.map), else in assets_halo/pc. Custom
 * Edition's resource maps (bitmaps.map, sounds.map, loc.map) go in
 * assets_halo/ce. An OpenSauce map (a .yelo file, or a Custom Edition map
 * with OpenSauce's header at 0x70) goes in assets_halo/os. An Xbox map (version 5) goes in assets_halo/maps,
 * as the disc image's do (LauncherActivity: a maps folder copied from a
 * console or a computer, picked as files or as a .zip). A map replaces a file of the
 * same name in its folder; it is written under another name first and
 * renamed once whole, so the game never reads a half-copied map.
 *
 * An Xbox map pack (Halo CE+ Xbox and the like: maps saved under the disc's
 * own file names) goes in a folder of its own, assets_halo/<pack>, never over
 * the disc's maps: a map the library of known packs has
 * (port/assets/maps/xbox_mod_maps.json, its fingerprint as map_packs.c
 * makes it) goes in its pack's folder, and so do the other Xbox maps of the
 * same .zip (or the same pick), with the pack's maplist.txt. A pack the
 * library doesn't know is one whose .zip (or pick) has a maplist.txt: its
 * folder is named for the .zip. The Xbox maps of an import are written to
 * assets_halo/.import first and moved to their folder once the whole .zip
 * is read.
 *
 * Two more kinds go through the same picker. SPV3's release zip
 * (SPV3.3.0.zip) is installed by the game's own installer (Spv3Installer),
 * read where it is. Chimera's Lua scripts (.lua files, or .zip archives
 * with them) go where the game looks for them, as Chimera lays them out:
 * chimera/lua/scripts/global, or chimera/lua/scripts/map for a zip's
 * scripts under a map folder, and chimera/lua/modules for a zip's modules
 * (port/linux/game/lua_scripting.c). A map's own script needs nothing:
 * it is in the map.
 *
 * Halo 2's and Halo 3's maps (MCC's maps folders, or the Xbox's and the
 * Xbox 360's) go in their set's folder beside assets_halo, as the game reads
 * them on a computer (Halo2Files), with the .dat files and folders beside
 * them: picked as files, as a .zip, or as the folder itself ("A folder",
 * the system's folder picker, which reads it in place). A disc image (.iso,
 * .xiso) of Halo, Halo 2 or Halo 3 has its maps folder copied out of it,
 * read where it is a piece at a time (XisoExtractor.extractDisc).
 */
final class MapImporter {
    static final int REQUEST_CODE = 403, REQUEST_CODE_FOLDER = 404;

    private static final int CACHE_SIGNATURE = 0x68656164; // 'head'
    private static final int XBOX_VERSION = 5;
    private static final int HALO_PC_VERSION = 7;
    private static final int CUSTOM_EDITION_VERSION = 609;
    /** OpenSauce's header in the cache header's padding: its signature, 'yelo' */
    private static final int OPENSAUCE_HEADER = 0x70;
    private static final int OPENSAUCE_SIGNATURE = 0x79656C6F;
    /** a map file, at most (the largest community maps are a few hundred MB) */
    private static final long MAXIMUM_MAP_SIZE = 2048L << 20;

    private MapImporter() {
    }

    /** whether a request code is one of the import's pickers' */
    static boolean isRequest(int requestCode) {
        return requestCode == REQUEST_CODE || requestCode == REQUEST_CODE_FOLDER;
    }

    /**
     * files (the system's file picker: one or more .map, .zip, .lua or
     * disc image files) or a folder (its folder picker: a maps folder, a
     * Halo 2 or Halo 3 one too), as the player picks; cancelled runs (on the
     * UI thread) when the player picks neither
     */
    static void choose(Activity activity, Runnable cancelled) {
        // (Download from Steam runs in the game: offered once the game can start, LauncherActivity.canStart)
        boolean steam = activity instanceof HaloActivity || LauncherActivity.canStart(activity.getExternalFilesDir(null));
        String[] items = steam ? new String[] { "Files", "A folder", "Download from Steam (MCC)" }
            : new String[] { "Files", "A folder" };
        new AlertDialog.Builder(activity).setTitle("Import")
            .setItems(items, (dialog, which) -> {
                if (which == 2) {
                    downloadFromSteam(activity);
                    if (!(activity instanceof HaloActivity) && cancelled != null)
                        cancelled.run();
                    return;
                }
                if (!(which == 0 ? chooseFiles(activity) : chooseFolder(activity)) && cancelled != null)
                    cancelled.run();
            })
            .setOnCancelListener(dialog -> { if (cancelled != null) cancelled.run(); })
            .show();
    }

    /**
     * "Download from Steam (MCC)": the player's own Halo 2, Halo 3 and Halo
     * CE files from MCC, straight from Steam for their account, in the Delta
     * Guide's WORKSHOP (the game's own Steam download: it asks Steam whether
     * the account owns each game, and shows the size, before GET). In the
     * game it opens there; from the launcher icon's shortcut the game starts
     * and opens there.
     */
    private static void downloadFromSteam(Activity activity) {
        if (activity instanceof HaloActivity) {
            ((HaloActivity) activity).openSteamDownloads();
            return;
        }
        Intent intent = new Intent(activity, HaloActivity.class);
        intent.putExtra(HaloActivity.EXTRA_STEAM_DOWNLOADS, true);
        // (no Xbox maps: the game starts in Halo 2's or Halo 3's first set, which plays without them)
        java.io.File data = activity.getExternalFilesDir(null);
        if (data != null && !LauncherActivity.haveXboxMaps(data) && !Halo2Files.modes(data).isEmpty())
            intent.putExtra(HaloActivity.EXTRA_MODE, Halo2Files.modes(data).get(0)[0]);
        intent.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK | Intent.FLAG_ACTIVITY_SINGLE_TOP);
        activity.startActivity(intent);
    }

    private static boolean chooseFolder(Activity activity) {
        Intent intent = new Intent(Intent.ACTION_OPEN_DOCUMENT_TREE);
        try {
            activity.startActivityForResult(intent, REQUEST_CODE_FOLDER);
            return true;
        } catch (android.content.ActivityNotFoundException e) {
            new AlertDialog.Builder(activity).setTitle("Import")
                .setMessage("No folder picker is available.").setPositiveButton("OK", null).show();
            return false;
        }
    }

    /** the system's file picker, for one or more .map or .zip files */
    private static boolean chooseFiles(Activity activity) {
        Intent intent = new Intent(Intent.ACTION_OPEN_DOCUMENT);
        intent.addCategory(Intent.CATEGORY_OPENABLE);
        // (maps have no MIME type of their own: any file, checked when read)
        intent.setType("*/*");
        intent.putExtra(Intent.EXTRA_ALLOW_MULTIPLE, true);
        try {
            activity.startActivityForResult(intent, REQUEST_CODE);
            return true;
        } catch (android.content.ActivityNotFoundException e) {
            new AlertDialog.Builder(activity).setTitle("Import")
                .setMessage("No document picker is available.").setPositiveButton("OK", null).show();
            return false;
        }
    }

    /**
     * The picker's result: copies the files away from the UI thread, showing
     * what it is doing, then what it did; then runs done (on the UI thread,
     * also when nothing was picked).
     */
    static void handleResult(Activity activity, int resultCode, Intent data, Runnable done) {
        List<Uri> picked = new ArrayList<>();
        Uri folder = null;
        if (resultCode == Activity.RESULT_OK && data != null && data.getData() != null
                && DocumentsContract.isTreeUri(data.getData())) {
            folder = data.getData();
            picked.add(folder);
        } else if (resultCode == Activity.RESULT_OK && data != null) {
            ClipData clip = data.getClipData();
            if (clip != null) {
                for (int i = 0; i < clip.getItemCount(); i++)
                    if (clip.getItemAt(i).getUri() != null)
                        picked.add(clip.getItemAt(i).getUri());
            } else if (data.getData() != null) {
                picked.add(data.getData());
            }
        }
        File dataRoot = activity.getExternalFilesDir(null);
        if (picked.isEmpty() || dataRoot == null) {
            if (done != null)
                done.run();
            return;
        }

        TextView text = new TextView(activity);
        int padding = (int) (24 * activity.getResources().getDisplayMetrics().density);
        text.setPadding(padding, padding / 2, padding, 0);
        text.setText("Starting...");
        AlertDialog progress = new AlertDialog.Builder(activity).setTitle("Importing")
            .setView(text).setCancelable(false).show();
        Handler handler = new Handler(Looper.getMainLooper());
        // (an SPV3 install takes minutes: the screen stays on through it)
        activity.getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);

        Uri tree = folder;
        new Thread(() -> {
            Report report = new Report();
            Packs packs = Packs.load(activity);
            Status status = line -> handler.post(() -> text.setText(line));
            // (the .map files picked as files: one group, as a .zip is)
            Group loose = new Group("", dataRoot);
            if (tree != null) {
                importFolder(activity, tree, dataRoot, report, status, packs);
            } else {
                for (Uri uri : picked)
                    importDocument(activity, uri, dataRoot, report, status, packs, loose);
            }
            placeXboxMaps(loose, dataRoot, packs, report);
            loose.halo.place(report.games, report.skipped);
            deleteTree(new File(dataRoot, STAGING));
            deleteTree(new File(dataRoot, Halo2Files.STAGING));
            handler.post(() -> {
                if (activity.isFinishing() || activity.isDestroyed())
                    return;
                if (!(activity instanceof HaloActivity))
                    activity.getWindow().clearFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
                progress.dismiss();
                new AlertDialog.Builder(activity).setTitle("Import").setMessage(report.summary())
                    .setPositiveButton("OK", null)
                    .setOnDismissListener(d -> { if (done != null) done.run(); }).show();
            });
        }, "halo-map-import").start();
    }

    interface Status extends Halo2Files.Status {
    }

    /** what an import did, for the player */
    private static final class Report {
        final List<String> imported = new ArrayList<>();
        final List<String> scripts = new ArrayList<>();
        final List<String> skipped = new ArrayList<>();
        String spv3;
        /** a disc image's maps copied: what, for the player */
        String disc;
        /** Halo 2's and Halo 3's sets imported, a line a set (Halo2Files.Import.place) */
        final List<String> games = new ArrayList<>();

        String summary() {
            StringBuilder text = new StringBuilder();
            if (spv3 != null)
                text.append(spv3).append("\n\n");
            if (disc != null)
                text.append(disc).append("\n\n");
            if (!games.isEmpty())
                text.append("Imported Halo 2 and Halo 3 maps:\n").append(String.join("\n", games))
                    .append("\n\nStart the game again and choose them in Play.\n\n");
            if (!scripts.isEmpty())
                text.append("Imported ").append(scripts.size()).append(scripts.size() == 1 ? " script:\n" : " scripts:\n")
                    .append(String.join("\n", scripts)).append("\n\nThey run the next time the game starts.\n\n");
            if (imported.isEmpty()) {
                if (spv3 == null && disc == null && games.isEmpty() && scripts.isEmpty())
                    text.append("No maps were imported.");
            } else
                text.append("Imported ").append(imported.size()).append(imported.size() == 1 ? " map:\n" : " maps:\n")
                    .append(String.join("\n", imported))
                    .append("\n\nThey are listed in the multiplayer map list the next time it opens.");
            if (!skipped.isEmpty()) {
                while (text.length() > 0 && text.charAt(text.length() - 1) == '\n')
                    text.setLength(text.length() - 1);
                text.append(text.length() > 0 ? "\n\n" : "").append("Left out:\n").append(String.join("\n", skipped));
            }
            return text.toString().trim();
        }
    }

    private static String displayName(Activity activity, Uri uri) {
        try (Cursor cursor = activity.getContentResolver().query(uri,
                new String[] { OpenableColumns.DISPLAY_NAME }, null, null, null)) {
            if (cursor != null && cursor.moveToFirst() && !cursor.isNull(0))
                return cursor.getString(0);
        } catch (RuntimeException e) {
            // (named by its address below)
        }
        String path = uri.getLastPathSegment();
        return path != null ? path : "file";
    }

    /** a file's name without any folders before it */
    private static String baseName(String name) {
        int slash = Math.max(name.lastIndexOf('/'), name.lastIndexOf('\\'));
        return slash >= 0 ? name.substring(slash + 1) : name;
    }

    private static boolean endsWith(String name, String ending) {
        return name.toLowerCase(Locale.ROOT).endsWith(ending);
    }

    private static void importDocument(Activity activity, Uri uri, File dataRoot, Report report, Status status,
            Packs packs, Group loose) {
        String name = baseName(displayName(activity, uri));
        if (endsWith(name, ".zip") && Spv3Installer.isRelease(activity, uri)) {
            status.show("Installing SPV3 from " + name);
            String error = Spv3Installer.install(activity, uri, dataRoot, (file, done, total) ->
                status.show("Installing SPV3: " + file + (total > 0 ? " (" + (done >> 20) + " of " + (total >> 20)
                    + " MB)" : "")));
            if (error == null)
                report.spv3 = "SPV3 is installed. Start the game again and choose SPV3.";
            else
                report.skipped.add(name + ": " + error);
            return;
        }
        if (endsWith(name, ".zip")) {
            importZip(activity, uri, name, dataRoot, report, status, packs);
            return;
        }
        if (endsWith(name, ".iso") || endsWith(name, ".xiso")) {
            importDisc(activity, uri, name, dataRoot, report, status);
            return;
        }
        if (Halo2Files.unused(name)) {
            report.skipped.add(name + ": not used by the game");
            return;
        }
        try (InputStream input = activity.getContentResolver().openInputStream(uri)) {
            if (input == null)
                throw new IOException("it could not be opened");
            if (endsWith(name, ".map") || endsWith(name, ".yelo")) {
                importMap(input, name, name, dataRoot, report, status, "", loose);
            } else if (name.equalsIgnoreCase("maplist.txt")) {
                loose.maplist = readSmall(input);
            } else if (endsWith(name, ".lua")) {
                importScript(input, name, dataRoot, report);
            } else if (endsWith(name, ".dat")) {
                loose.halo.other(name, input, status);
            } else {
                report.skipped.add(name + ": not a .map, .lua, .zip or disc image file");
            }
        } catch (IOException | RuntimeException e) {
            report.skipped.add(name + ": " + e.getMessage());
        }
    }

    /**
     * A .zip's maps, scripts and maplist.txt. It is read by its directory at
     * its end (ZipEntries), which reads any zip, a streamed one too; only a
     * file that can't be read in place (a cloud file handed over as a pipe)
     * is read from the start with ZipInputStream.
     */
    private static void importZip(Activity activity, Uri uri, String name, File dataRoot, Report report,
            Status status, Packs packs) {
        int[] found = { 0 };
        Group group = new Group(name, dataRoot);
        ZipEntries.Visitor visitor = visitor(name, dataRoot, report, status, group, found);
        try (ParcelFileDescriptor descriptor = activity.getContentResolver().openFileDescriptor(uri, "r")) {
            if (descriptor == null)
                throw new IOException("it could not be opened");
            if (descriptor.getStatSize() >= 0) {
                try (FileInputStream file = new FileInputStream(descriptor.getFileDescriptor())) {
                    ZipEntries.read(file.getChannel(), visitor);
                }
            } else {
                try (InputStream input = new ParcelFileDescriptor.AutoCloseInputStream(descriptor.dup());
                     ZipInputStream zip = new ZipInputStream(new BufferedInputStream(input))) {
                    for (ZipEntry entry; (entry = zip.getNextEntry()) != null; ) {
                        InputStream data = new java.io.FilterInputStream(zip) {
                            @Override
                            public void close() {
                                // (the zip stays open for its next file)
                            }
                        };
                        visitor.entry(entry.getName(), entry.isDirectory(), () -> data);
                    }
                }
            }
        } catch (java.util.zip.ZipException e) {
            report.skipped.add(name + ": couldn't read this zip (" + e.getMessage() + ")");
            return;
        } catch (IOException | RuntimeException e) {
            report.skipped.add(name + ": " + e.getMessage());
            return;
        }
        placeXboxMaps(group, dataRoot, packs, report);
        group.halo.place(report.games, report.skipped);
        if (found[0] == 0)
            report.skipped.add(name + ": no .map or .lua files in it");
    }

    /**
     * what a .zip's or a folder's files are read by (named name to the
     * player): each map, script and maplist.txt, and the files beside Halo
     * 2's and Halo 3's maps, into group; found counts the maps and scripts
     */
    private static ZipEntries.Visitor visitor(String name, File dataRoot, Report report, Status status, Group group,
            int[] found) {
        return (path, directory, source) -> {
            String entryName = baseName(path);
            if (directory)
                return;
            String font = Halo2Files.Import.fontPath(path);
            if (font != null) {
                found[0]++;
                try (InputStream data = source.open()) {
                    group.halo.font(font, data, status);
                } catch (IOException e) {
                    report.skipped.add(name + ": " + entryName + ": " + e.getMessage());
                }
                return;
            }
            boolean script = endsWith(entryName, ".lua");
            boolean map = endsWith(entryName, ".map") || endsWith(entryName, ".yelo");
            boolean maplist = entryName.equalsIgnoreCase("maplist.txt");
            boolean beside = !script && !map && !maplist && Halo2Files.Import.beside(path);
            if (!script && !map && !maplist && !beside)
                return;
            if (Halo2Files.unused(entryName)) {
                report.skipped.add(name + ": " + entryName + ": not used by the game");
                return;
            }
            if (script || map)
                found[0]++;
            try (InputStream data = source.open()) {
                if (script)
                    importScript(data, path, dataRoot, report);
                else if (map)
                    importMap(data, path, entryName, dataRoot, report, status, name + ": ", group);
                else if (maplist)
                    group.maplist = readSmall(data);
                else
                    group.halo.other(path, data, status);
            } catch (IOException e) {
                report.skipped.add(name + ": " + entryName + ": " + e.getMessage());
            }
        };
    }

    /** the most files and folders deep a picked folder is read */
    private static final int MAXIMUM_FOLDER_FILES = 8192, MAXIMUM_FOLDER_DEPTH = 8;

    /**
     * A folder picked with the system's folder picker (a maps folder: an
     * Xbox one, MCC's Halo 2 or Halo 3 one): its files read in place, each as
     * a .zip's are, with their paths below the folder's parent (so a Halo 3
     * folder's info and fonts keep their place)
     */
    private static void importFolder(Activity activity, Uri tree, File dataRoot, Report report, Status status,
            Packs packs) {
        String rootId = DocumentsContract.getTreeDocumentId(tree);
        String name = baseName(displayName(activity, DocumentsContract.buildDocumentUriUsingTree(tree, rootId)));
        int[] found = { 0 };
        Group group = new Group(name, dataRoot);
        ZipEntries.Visitor visitor = visitor(name, dataRoot, report, status, group, found);
        status.show("Reading " + name);
        try {
            walkFolder(activity, tree, rootId, name, 0, visitor, new int[] { 0 });
        } catch (IOException | RuntimeException e) {
            report.skipped.add(name + ": " + e.getMessage());
        }
        placeXboxMaps(group, dataRoot, packs, report);
        group.halo.place(report.games, report.skipped);
        if (found[0] == 0)
            report.skipped.add(name + ": no .map or .lua files in it");
    }

    private static void walkFolder(Activity activity, Uri tree, String id, String path, int depth,
            ZipEntries.Visitor visitor, int[] count) throws IOException {
        if (depth > MAXIMUM_FOLDER_DEPTH)
            return;
        List<String[]> children = new ArrayList<>();
        try (Cursor cursor = activity.getContentResolver().query(
                DocumentsContract.buildChildDocumentsUriUsingTree(tree, id),
                new String[] { DocumentsContract.Document.COLUMN_DOCUMENT_ID,
                    DocumentsContract.Document.COLUMN_DISPLAY_NAME, DocumentsContract.Document.COLUMN_MIME_TYPE },
                null, null, null)) {
            while (cursor != null && cursor.moveToNext()) {
                if (++count[0] > MAXIMUM_FOLDER_FILES)
                    throw new IOException("more files than a maps folder has");
                children.add(new String[] { cursor.getString(0), cursor.getString(1), cursor.getString(2) });
            }
        }
        for (String[] child : children) {
            String childPath = path + "/" + child[1];
            if (DocumentsContract.Document.MIME_TYPE_DIR.equals(child[2])) {
                walkFolder(activity, tree, child[0], childPath, depth + 1, visitor, count);
                continue;
            }
            Uri document = DocumentsContract.buildDocumentUriUsingTree(tree, child[0]);
            visitor.entry(childPath, false, () -> {
                InputStream input = activity.getContentResolver().openInputStream(document);
                if (input == null)
                    throw new IOException("it could not be opened");
                return input;
            });
        }
    }

    /**
     * a disc image (Halo's Xbox disc, Halo 2's, Halo 3's Xbox 360 disc):
     * its maps folder copied out where the game reads it, the image read in
     * place (XisoExtractor.extractDisc)
     */
    private static void importDisc(Activity activity, Uri uri, String name, File dataRoot, Report report,
            Status status) {
        try (ParcelFileDescriptor descriptor = activity.getContentResolver().openFileDescriptor(uri, "r")) {
            if (descriptor == null || descriptor.getStatSize() < 0)
                throw new IOException("it can't be read in place (copy it to the device first)");
            try (FileInputStream file = new FileInputStream(descriptor.getFileDescriptor())) {
                int game = XisoExtractor.extractDisc(file.getChannel(), dataRoot, (path, done, total) ->
                    status.show("Copying maps/" + path + " (" + (done >> 20) + " of " + (total >> 20) + " MB)"));
                report.disc = game == XisoExtractor.GAME_HALO ? "Copied Halo's maps from " + name + "."
                    : "Copied " + (game == XisoExtractor.GAME_HALO3 ? "Halo 3" : "Halo 2") + "'s maps from " + name
                        + ". Start the game again to play them.";
            }
        } catch (IOException | RuntimeException e) {
            report.skipped.add(name + ": " + e.getMessage());
        }
    }

    /** the most a script, or a module, may be (the game reads 4 MB at most) */
    private static final long MAXIMUM_SCRIPT_SIZE = 4L << 20;

    /**
     * the folder under the data folder a script goes in, by its path in a
     * zip (or its name alone): a module under modules/ keeps its folders
     * after it; a script under a map/ folder is a map's; any other is
     * global. Null for a path that would leave the folder.
     */
    static String scriptTarget(String path) {
        String[] parts = path.replace('\\', '/').split("/");
        List<String> kept = new ArrayList<>();
        for (String part : parts) {
            if (part.isEmpty() || part.equals("."))
                continue;
            if (part.equals("..") || part.contains(":"))
                return null;
            kept.add(part);
        }
        if (kept.isEmpty())
            return null;
        String leaf = kept.get(kept.size() - 1);
        for (int index = kept.size() - 2; index >= 0; index--) {
            String folder = kept.get(index).toLowerCase(Locale.ROOT);
            if (folder.equals("modules")) {
                List<String> rest = kept.subList(index + 1, kept.size());
                if (rest.size() > 8)
                    return null;
                return "chimera/lua/modules/" + String.join("/", rest);
            }
            if (folder.equals("map"))
                return "chimera/lua/scripts/map/" + leaf;
            if (folder.equals("global"))
                break;
        }
        return "chimera/lua/scripts/global/" + leaf;
    }

    private static void importScript(InputStream input, String path, File dataRoot, Report report)
            throws IOException {
        String target = scriptTarget(path);
        if (target == null) {
            report.skipped.add(baseName(path) + ": not a script's place");
            return;
        }
        File file = new File(dataRoot, target);
        File directory = file.getParentFile();
        if (directory == null || (!directory.isDirectory() && !directory.mkdirs()))
            throw new IOException("could not make " + target);
        File partial = new File(directory, file.getName() + ".part");
        long written = 0;
        try (OutputStream output = new FileOutputStream(partial)) {
            byte[] buffer = new byte[1 << 16];
            for (int size; (size = input.read(buffer)) > 0; ) {
                output.write(buffer, 0, size);
                written += size;
                if (written > MAXIMUM_SCRIPT_SIZE)
                    throw new IOException("larger than a script may be");
            }
        } catch (IOException e) {
            partial.delete();
            throw e;
        }
        if (file.exists() && !file.delete()) {
            partial.delete();
            throw new IOException("could not replace " + target);
        }
        if (!partial.renameTo(file)) {
            partial.delete();
            throw new IOException("could not write " + target);
        }
        report.scripts.add(target);
    }

    private static int littleEndian(byte[] bytes, int offset) {
        return (bytes[offset] & 0xFF) | (bytes[offset + 1] & 0xFF) << 8 | (bytes[offset + 2] & 0xFF) << 16
            | (bytes[offset + 3] & 0xFF) << 24;
    }

    private static int readFully(InputStream input, byte[] buffer) throws IOException {
        int total = 0;
        for (int size; total < buffer.length && (size = input.read(buffer, total, buffer.length - total)) > 0; )
            total += size;
        return total;
    }

    /** the folder a map belongs in, by its name and header; null to leave it out */
    private static String folderFor(String name, byte[] header, int headerSize) {
        String lower = name.toLowerCase(Locale.ROOT);
        if (lower.equals("bitmaps.map") || lower.equals("sounds.map") || lower.equals("loc.map"))
            return "assets_halo/ce";
        if (headerSize < 8 || littleEndian(header, 0) != CACHE_SIGNATURE)
            return null;
        int version = littleEndian(header, 4);
        boolean openSauce = lower.endsWith(".yelo") || (headerSize >= OPENSAUCE_HEADER + 4
            && littleEndian(header, OPENSAUCE_HEADER) == OPENSAUCE_SIGNATURE);
        // (a mod's own menus need its own folder, with its maps: not here)
        if (version == CUSTOM_EDITION_VERSION && openSauce)
            return !lower.equals("ui.yelo") ? "assets_halo/os" : null;
        if (version == CUSTOM_EDITION_VERSION)
            return "assets_halo/ce";
        if (version == HALO_PC_VERSION)
            return lower.matches(".*_[0-9]+\\.map") ? "assets_halo/md" : "assets_halo/pc";
        if (version == XBOX_VERSION)
            return "assets_halo/maps";
        return null;
    }

    private static void importMap(InputStream input, String path, String name, File dataRoot, Report report,
            Status status, String from, Group group) throws IOException {
        // (enough for Halo 3's header, which ends at 0x4000: Halo2Files.kind)
        byte[] header = new byte[Halo2Files.HEADER_SIZE];
        int headerSize = readFully(input, header);
        String folder = folderFor(name, header, headerSize);
        int haloKind = folder == null ? Halo2Files.kind(header, headerSize) : Halo2Files.NONE;
        if (haloKind != Halo2Files.NONE) {
            group.halo.map(path, haloKind, header, headerSize, input, status);
            return;
        }
        if (folder == null) {
            boolean yelo = endsWith(name, ".yelo") || (headerSize >= OPENSAUCE_HEADER + 4
                && littleEndian(header, OPENSAUCE_HEADER) == OPENSAUCE_SIGNATURE);
            report.skipped.add(from + name + (yelo ? ": OpenSauce map, not played on Android"
                : ": not a Halo map"));
            return;
        }

        // (an Xbox map: placed once its whole .zip is read, placeXboxMaps)
        boolean xbox = folder.equals(XBOX_FOLDER);
        if (xbox)
            folder = STAGING;
        File directory = new File(dataRoot, folder);
        if (!directory.isDirectory() && !directory.mkdirs())
            throw new IOException("could not make " + folder);
        File target = new File(directory, name);
        File partial = new File(directory, name + ".part");
        long written = headerSize;
        status.show("Copying " + name + " to " + folder);
        try (OutputStream output = new FileOutputStream(partial)) {
            output.write(header, 0, headerSize);
            byte[] buffer = new byte[1 << 16];
            long reported = 0;
            for (int size; (size = input.read(buffer)) > 0; ) {
                output.write(buffer, 0, size);
                written += size;
                if (written > MAXIMUM_MAP_SIZE)
                    throw new IOException("larger than any map");
                if (written - reported >= (8 << 20)) {
                    reported = written;
                    status.show("Copying " + name + " to " + folder + " (" + (written >> 20) + " MB)");
                }
            }
        } catch (IOException e) {
            partial.delete();
            throw e;
        }
        if (target.exists() && !target.delete()) {
            partial.delete();
            throw new IOException("could not replace " + folder + "/" + name);
        }
        if (!partial.renameTo(target)) {
            partial.delete();
            throw new IOException("could not write " + folder + "/" + name);
        }
        if (xbox)
            group.xboxMaps.add(target);
        else
            report.imported.add(folder + "/" + name);
    }

    /** the disc's maps' folder, and where an import's Xbox maps wait for their folder */
    private static final String XBOX_FOLDER = "assets_halo/maps", STAGING = "assets_halo/.import";

    /** the Xbox maps of one .zip, or of the files picked */
    private static final class Group {
        private static int count;
        final String name;
        final List<File> xboxMaps = new ArrayList<>();
        /** its maplist.txt, if it has one: a map pack */
        byte[] maplist;
        /** its Halo 2 and Halo 3 files */
        final Halo2Files.Import halo;
        Group(String name, File dataRoot) {
            this.name = name;
            synchronized (Group.class) {
                halo = new Halo2Files.Import(dataRoot, ++count);
            }
        }
    }

    /** the library of known Xbox map packs (port/assets/maps/README.md), from the app's assets */
    private static final class Packs {
        final Map<Long, String> packOf = new HashMap<>();
        final Map<String, String> names = new HashMap<>();
        final Map<String, String> aliases = new HashMap<>();

        static Packs load(Activity activity) {
            Packs packs = new Packs();
            try (InputStream input = activity.getAssets().open("xbox_mod_maps.json")) {
                org.json.JSONObject library = new org.json.JSONObject(new String(readAll(input, 1 << 20),
                    StandardCharsets.UTF_8));
                org.json.JSONObject known = library.getJSONObject("packs");
                for (java.util.Iterator<String> ids = known.keys(); ids.hasNext(); ) {
                    String id = ids.next();
                    org.json.JSONObject pack = known.getJSONObject(id);
                    packs.names.put(id, pack.optString("name", id));
                    org.json.JSONArray more = pack.optJSONArray("aliases");
                    for (int i = 0; more != null && i < more.length(); i++)
                        packs.aliases.put(more.getString(i), id);
                }
                org.json.JSONArray maps = library.getJSONArray("maps");
                for (int i = 0; i < maps.length(); i++) {
                    org.json.JSONObject map = maps.getJSONObject(i);
                    packs.packOf.put(Long.parseLong(map.getString("fingerprint"), 16), map.getString("pack"));
                }
            } catch (IOException | org.json.JSONException | NumberFormatException e) {
                // (without it, a pack is known by its maplist.txt alone)
            }
            return packs;
        }
    }

    /**
     * a map file's fingerprint, as map_packs.c's map_pack_fingerprint_read makes it: FNV-1a (32 bits)
     * over the size (4 bytes, little endian) and 16 samples of at most 64 KB at size / 16 * i; 1 for 0
     */
    static long fingerprint(File file) throws IOException {
        try (RandomAccessFile input = new RandomAccessFile(file, "r")) {
            long size = input.length() & 0xFFFFFFFFL;
            long value = 2166136261L;
            byte[] bytes = new byte[0x10000];
            for (int i = 0; i < 4; i++)
                value = ((value ^ ((size >> (8 * i)) & 0xFF)) * 16777619L) & 0xFFFFFFFFL;
            for (int sample = 0; sample < 16; sample++) {
                long offset = size / 16 * sample;
                int count = (int) Math.min(size - offset, bytes.length);
                input.seek(offset);
                input.readFully(bytes, 0, count);
                for (int i = 0; i < count; i++)
                    value = ((value ^ (bytes[i] & 0xFF)) * 16777619L) & 0xFFFFFFFFL;
            }
            return value != 0 ? value : 1;
        }
    }

    /** a pack's folder name made of a .zip's name: 1 to 8 lowercase letters and digits, never the game's own */
    static String packFolderFor(String zipName, Packs packs) {
        String base = baseName(zipName).replaceAll("(?i)\\.zip$", "").toLowerCase(Locale.ROOT);
        StringBuilder id = new StringBuilder();
        for (char c : base.toCharArray())
            if (((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) && id.length() < 8)
                id.append(c);
        String folder = id.toString();
        if (packs.aliases.containsKey(folder))
            return packs.aliases.get(folder);
        if (folder.isEmpty() || java.util.Arrays.asList("ce", "md", "pc", "de", "fr", "es", "it", "maps", "os",
                "spv3", "mcc", "bink").contains(folder) && !packs.names.containsKey(folder))
            return "pack";
        return folder;
    }

    /**
     * places a group's Xbox maps: a pack's in assets_halo/<pack> (the pack of a map the library knows,
     * else the group's, named for its .zip, when it has a maplist.txt), the others in assets_halo/maps
     */
    private static void placeXboxMaps(Group group, File dataRoot, Packs packs, Report report) {
        if (group.xboxMaps.isEmpty())
            return;
        Map<File, String> packOf = new HashMap<>();
        String groupPack = null;
        for (File map : group.xboxMaps) {
            try {
                String pack = packs.packOf.get(fingerprint(map));
                if (pack != null) {
                    packOf.put(map, pack);
                    if (groupPack == null)
                        groupPack = pack;
                }
            } catch (IOException e) {
                // (placed by its group)
            }
        }
        if (groupPack == null && group.maplist != null)
            groupPack = packFolderFor(group.name.isEmpty() ? "pack" : group.name, packs);
        for (File map : group.xboxMaps) {
            String pack = packOf.containsKey(map) ? packOf.get(map) : groupPack;
            String folder = pack != null ? "assets_halo/" + pack : XBOX_FOLDER;
            File directory = new File(dataRoot, folder), target = new File(directory, map.getName());
            if ((!directory.isDirectory() && !directory.mkdirs()) || (target.exists() && !target.delete())
                    || !map.renameTo(target)) {
                map.delete();
                report.skipped.add(map.getName() + ": could not write " + folder + "/" + map.getName());
                continue;
            }
            report.imported.add(folder + "/" + map.getName()
                + (pack != null && packs.names.containsKey(pack) ? " (" + packs.names.get(pack) + ")" : ""));
        }
        if (groupPack != null && group.maplist != null) {
            File list = new File(new File(dataRoot, "assets_halo/" + groupPack), "maplist.txt");
            try (OutputStream output = new FileOutputStream(list)) {
                output.write(group.maplist);
            } catch (IOException e) {
                report.skipped.add("maplist.txt: " + e.getMessage());
            }
        }
    }

    /** a small file read whole (a pack's maplist.txt) */
    private static byte[] readSmall(InputStream input) throws IOException {
        return readAll(input, 64 << 10);
    }

    private static byte[] readAll(InputStream input, int most) throws IOException {
        ByteArrayOutputStream bytes = new ByteArrayOutputStream();
        byte[] buffer = new byte[8192];
        for (int size; (size = input.read(buffer)) > 0; ) {
            bytes.write(buffer, 0, size);
            if (bytes.size() > most)
                throw new IOException("larger than expected");
        }
        return bytes.toByteArray();
    }

    private static void deleteTree(File file) {
        File[] children = file.listFiles();
        if (children != null)
            for (File child : children)
                deleteTree(child);
        file.delete();
    }
}

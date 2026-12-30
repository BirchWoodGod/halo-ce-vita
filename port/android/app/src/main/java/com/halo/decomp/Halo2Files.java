package com.halo.decomp;

import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.HashSet;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Locale;
import java.util.Map;
import java.util.Set;

/**
 * Halo 2's and Halo 3's maps, for Project Ark's Halo 2 and Halo 3 modes
 * (port/linux/game/halo2_mode.c), where the game reads them on a computer
 * (port/linux/src/halo2_files.c): one folder per set of files in the data
 * folder, beside assets_halo. maps_halo2_mcc is MCC's halo2/h2_maps_win64_dx11
 * folder, maps_halo2_xbox the Xbox disc's maps folder, maps_halo3_mcc MCC's
 * halo3/maps folder (with its info and fonts folders), maps_halo3_xbox360
 * the Xbox 360 disc's maps folder.
 *
 * A file's set is told by its header, as content_map_kind_of tells it
 * (port/linux/game/content_map_header.h): 'head' and the cache version (8
 * the Xbox's Halo 2; 13 all three MCC games, told apart by where the header
 * ends, its 'foot': 0x37C Halo 2, 0x3FFC Halo 3; 11 big-endian the Xbox
 * 360's Halo 3, 'foot' at 0x2FFC). A Halo 3 folder must hold one of Halo
 * 3's own levels (halo2_files.h's HALO3_FILES_LEVELS), as on a computer.
 *
 * The map import (MapImporter) stages an import's Halo 2 and Halo 3 files
 * (its maps, their .dat files and the folders beside them) here as it reads
 * them, then moves each set's files into its folder once the whole pick,
 * .zip or folder is read (Import.place), keeping the folders below the one
 * that holds shared.map. MCC's Halo 2 sounds_remastered.dat (1.5 GB) is
 * left out: the game never reads it.
 */
final class Halo2Files {
    static final int NONE = 0, HALO2_XBOX = 1, HALO2_MCC = 2, HALO3_MCC = 3, HALO3_XBOX360 = 4;
    /** the most of a file kind() reads: MCC's Halo 3 header */
    static final int HEADER_SIZE = 0x4000;

    private static final int HEAD = 0x68656164, FOOT = 0x666F6F74;
    private static final int VERSION_HALO2_XBOX = 8, VERSION_MCC = 13, VERSION_HALO3_X360 = 11;
    private static final int FOOT_HALO1 = 0x7FC, FOOT_MCC_HALO2 = 0x37C, FOOT_MCC_HALO3 = 0x3FFC,
        FOOT_X360_HALO3 = 0x2FFC;

    /** Halo 3's own levels (halo2_files.h's HALO3_FILES_LEVELS) */
    static final Set<String> HALO3_LEVELS = new HashSet<>(Arrays.asList(
        "010_jungle.map", "020_base.map", "030_outskirts.map", "040_voi.map", "050_floodvoi.map",
        "070_waste.map", "100_citadel.map", "110_hc.map", "120_halo.map",
        "armory.map", "bunkerworld.map", "chill.map", "chillout.map", "construct.map", "cyberdyne.map",
        "deadlock.map", "descent.map", "docks.map", "fortress.map", "ghosttown.map", "guardian.map",
        "isolation.map", "riverworld.map", "salvation.map", "sandbox.map", "shrine.map", "sidewinder.map",
        "snowbound.map", "spacecamp.map", "warehouse.map"));

    /** in the order the game prefers them (MCC's first), as the desktop's Play list has them */
    private static final int[] KINDS = { HALO2_MCC, HALO2_XBOX, HALO3_MCC, HALO3_XBOX360 };

    /** where staged files wait, in the data folder */
    static final String STAGING = ".import-halo2";

    private Halo2Files() {
    }

    private static int little(byte[] bytes, int offset) {
        return (bytes[offset] & 0xFF) | (bytes[offset + 1] & 0xFF) << 8 | (bytes[offset + 2] & 0xFF) << 16
            | (bytes[offset + 3] & 0xFF) << 24;
    }

    private static int big(byte[] bytes, int offset) {
        return (bytes[offset] & 0xFF) << 24 | (bytes[offset + 1] & 0xFF) << 16 | (bytes[offset + 2] & 0xFF) << 8
            | (bytes[offset + 3] & 0xFF);
    }

    /** a header's set (size bytes of it), or NONE: Halo 1's maps, and anything else, are NONE */
    static int kind(byte[] header, int size) {
        if (size < 8)
            return NONE;
        if (little(header, 0) == HEAD) {
            int version = little(header, 4);
            boolean footHalo1 = size >= FOOT_HALO1 + 4 && little(header, FOOT_HALO1) == FOOT;
            if (version == VERSION_HALO2_XBOX)
                return footHalo1 ? HALO2_XBOX : NONE;
            if (version != VERSION_MCC || footHalo1)
                return NONE;
            if (size >= FOOT_MCC_HALO2 + 4 && little(header, FOOT_MCC_HALO2) == FOOT)
                return HALO2_MCC;
            if (size >= FOOT_MCC_HALO3 + 4 && little(header, FOOT_MCC_HALO3) == FOOT)
                return HALO3_MCC;
            return NONE;
        }
        if (size >= FOOT_X360_HALO3 + 4 && big(header, 0) == HEAD && big(header, 4) == VERSION_HALO3_X360
                && big(header, FOOT_X360_HALO3) == FOOT)
            return HALO3_XBOX360;
        return NONE;
    }

    /** a set's folder in the data folder (halo2_files.h's HALO2_FILES_FOLDER_MCC and the rest) */
    static String folder(int kind) {
        switch (kind) {
        case HALO2_XBOX: return "maps_halo2_xbox";
        case HALO2_MCC: return "maps_halo2_mcc";
        case HALO3_MCC: return "maps_halo3_mcc";
        case HALO3_XBOX360: return "maps_halo3_xbox360";
        default: return null;
        }
    }

    /** a set's mode, for --mode (halo2_files.h's HALO2_FILES_MODE_ID_MCC and the rest), and its name */
    private static String modeId(int kind) {
        return folder(kind).substring("maps_".length());
    }

    /** (marked Beta, as the desktop game marks these modes: an early look) */
    private static String modeName(int kind) {
        switch (kind) {
        case HALO2_XBOX: return "Halo 2 (Xbox, Beta)";
        case HALO2_MCC: return "Halo 2 (MCC, Beta)";
        case HALO3_MCC: return "Halo 3 (MCC, Beta)";
        default: return "Halo 3 (Xbox 360, Beta)";
        }
    }

    static String game(int kind) {
        return kind == HALO3_MCC || kind == HALO3_XBOX360 ? "Halo 3" : "Halo 2";
    }

    /** a set's folder in the data folder, beside assets_halo, or in it (as the game also looks) */
    private static File found(File dataRoot, int kind) {
        for (File folder : new File[] { new File(dataRoot, folder(kind)),
                new File(new File(dataRoot, "assets_halo"), folder(kind)) }) {
            if (new File(folder, "shared.map").isFile())
                return folder;
        }
        return null;
    }

    /** the Halo 2 and Halo 3 modes this data folder can play: { id for --mode, name } */
    static List<String[]> modes(File dataRoot) {
        List<String[]> modes = new ArrayList<>();
        for (int kind : KINDS) {
            if (found(dataRoot, kind) != null)
                modes.add(new String[] { modeId(kind), modeName(kind) });
        }
        return modes;
    }

    /**
     * the folders the game makes Halo 2's and Halo 3's kit from, in its order
     * (halo2_files.c's halo2_files_kit_source: d:\maps, d:\maps_ce and
     * d:\mcc\halo1\maps), each by its name now and the one before 0.9.3;
     * then MCC's install in the game's own Steam library, where the Guide's
     * Download from Steam puts Halo CE's files
     */
    private static final String[] KIT_FOLDERS = { "assets_halo/maps", "maps", "assets_halo/ce", "maps_ce",
        "mcc/halo1/maps", "steam/steamapps/common/Halo The Master Chief Collection/halo1/maps" };

    /** the map the kit is made of (halo2_files.h's HALO2_FILES_KIT_MAP) */
    static final String KIT_MAP = "bloodgulch.map";

    /**
     * whether the data folder has Halo's bloodgulch.map where the game makes
     * Halo 2's and Halo 3's kit from it. Without it their modes can't load
     * their main menu, so the launcher says so rather than start them
     */
    static boolean kitMapPresent(File dataRoot) {
        for (String path : KIT_FOLDERS) {
            String[] names = new File(dataRoot, path).list();
            if (names == null)
                continue;
            for (String name : names) {
                if (name.equalsIgnoreCase(KIT_MAP) && new File(new File(dataRoot, path), name).isFile())
                    return true;
            }
        }
        return false;
    }

    /** whether a --mode id is one of Halo 2's or Halo 3's sets (modes) */
    static boolean isMode(String id) {
        for (int kind : KINDS) {
            if (modeId(kind).equals(id))
                return true;
        }
        return false;
    }

    /** whether the game never reads a file of a set's folder: left out of an import */
    static boolean unused(String name) {
        return name.equalsIgnoreCase("sounds_remastered.dat");
    }

    /**
     * a path from a .zip or a folder as '/'-separated parts, none of them
     * one that would leave the folder it is written in; null for such a path
     */
    static String safePath(String path) {
        List<String> kept = new ArrayList<>();
        for (String part : path.replace('\\', '/').split("/")) {
            if (part.isEmpty() || part.equals("."))
                continue;
            if (part.equals("..") || part.contains(":") || !XisoExtractor.isPlainName(part))
                return null;
            kept.add(part);
        }
        return kept.isEmpty() || kept.size() > 12 ? null : String.join("/", kept);
    }

    private static String parent(String path) {
        int slash = path.lastIndexOf('/');
        return slash >= 0 ? path.substring(0, slash) : "";
    }

    private static String leaf(String path) {
        return path.substring(path.lastIndexOf('/') + 1);
    }

    /** storage kept free while copying: past it, a copy stops */
    private static final long KEEP_FREE = 256L << 20;

    /** a copy's progress, for the player */
    interface Status {
        void show(String text);
    }

    /**
     * input into file (first as file.part, renamed once whole), header (its
     * first count bytes, already read) first; stops with "the storage is
     * full" before the device's storage runs out
     */
    static long copy(InputStream input, byte[] header, int count, File file, String shown, Status status)
            throws IOException {
        File directory = file.getParentFile();
        if (directory == null || (!directory.isDirectory() && !directory.mkdirs()))
            throw new IOException("could not make " + directory);
        File partial = new File(directory, file.getName() + ".part");
        long written = count, reported = 0, checked = 0;
        try (OutputStream output = new FileOutputStream(partial)) {
            if (count > 0)
                output.write(header, 0, count);
            byte[] buffer = new byte[1 << 20];
            for (int size; (size = input.read(buffer)) > 0; ) {
                if (written - checked >= (64L << 20) || checked == 0) {
                    checked = written;
                    if (directory.getUsableSpace() < KEEP_FREE + buffer.length)
                        throw new IOException("the device's storage is full ("
                            + (directory.getUsableSpace() >> 20) + " MB free)");
                }
                output.write(buffer, 0, size);
                written += size;
                if (written - reported >= (32L << 20)) {
                    reported = written;
                    status.show("Copying " + shown + " (" + (written >> 20) + " MB)");
                }
            }
        } catch (IOException e) {
            partial.delete();
            throw e;
        }
        if (file.exists() && !file.delete()) {
            partial.delete();
            throw new IOException("could not replace " + file.getName());
        }
        if (!partial.renameTo(file)) {
            partial.delete();
            throw new IOException("could not write " + file.getName());
        }
        return written;
    }

    /**
     * One import's Halo 2 and Halo 3 files (a pick of files, a .zip, a
     * folder), staged as they are read, placed once it is all read.
     */
    /** Halo 2's fonts' folder in the data folder, beside the maps' folders (h2_font.c finds it there) */
    static final String FONTS = "h2_fonts";

    static final class Import {
        private final File dataRoot, staging;
        /** each staged file's path in the import, and its set (NONE: a file beside the maps) */
        private final Map<String, Integer> staged = new LinkedHashMap<>();
        private final Map<String, Long> sizes = new LinkedHashMap<>();
        /** Halo 2's font files copied (font()) */
        private int fonts;
        private long fontBytes;

        Import(File dataRoot, int number) {
            this.dataRoot = dataRoot;
            this.staging = new File(new File(dataRoot, STAGING), Integer.toString(number));
        }

        /**
         * whether a file of an import that is not a map may be one beside
         * Halo 2's or Halo 3's maps: a .dat (Halo 2's textures and sounds),
         * or a file in a folder (Halo 3's info, fonts, images)
         */
        static boolean beside(String path) {
            String lower = path.toLowerCase(Locale.ROOT);
            for (String part : lower.split("/")) {
                if (NOT_MAPS.contains(part))
                    return false;
            }
            return lower.endsWith(".dat") || (lower.contains("/") && !lower.endsWith(".map")
                && !lower.endsWith(".lua") && !lower.endsWith(".txt") && !lower.endsWith(".zip")
                && !lower.endsWith(".dll") && !lower.endsWith(".cfg"));
        }

        /** MCC's folders beside its maps that the game never reads (a pick of a whole halo2 or halo3 folder) */
        private static final Set<String> NOT_MAPS = new HashSet<>(Arrays.asList(
            "preload", "prebuild", "terminals", "game_variants", "hopper_game_variants", "map_variants",
            "hopper_map_variants", "screenshots", "movie", "bink", "fmod", "waves"));

        /** a map of a set, its header (count bytes) already read from input */
        void map(String path, int kind, byte[] header, int count, InputStream input, Status status)
                throws IOException {
            add(path, kind, header, count, input, status);
        }

        /**
         * a file's path below an h2_fonts folder in the import (MCC's
         * halo2/h2_fonts: Halo 2's menus draw their words with it), else null
         */
        static String fontPath(String path) {
            String[] parts = path.replace('\\', '/').split("/");
            for (int i = 0; i < parts.length - 1; i++) {
                if (parts[i].equalsIgnoreCase(FONTS)) {
                    StringBuilder below = new StringBuilder();
                    for (int j = i + 1; j < parts.length; j++)
                        below.append(j > i + 1 ? "/" : "").append(parts[j]);
                    return below.toString();
                }
            }
            return null;
        }

        /** a file of Halo 2's fonts (fontPath(path) is below), straight into the data folder's h2_fonts */
        void font(String below, InputStream input, Status status) throws IOException {
            String safe = safePath(below);
            if (safe == null)
                return;
            fontBytes += copy(input, null, 0, new File(new File(dataRoot, FONTS), safe), leaf(safe), status);
            fonts++;
        }

        /** a file that may be beside a set's maps (beside()) */
        void other(String path, InputStream input, Status status) throws IOException {
            add(path, NONE, null, 0, input, status);
        }

        private void add(String path, int kind, byte[] header, int count, InputStream input, Status status)
                throws IOException {
            String safe = safePath(path);
            if (safe == null || staged.containsKey(safe))
                return;
            long size = copy(input, header, count, new File(staging, safe), leaf(safe), status);
            staged.put(safe, kind);
            sizes.put(safe, size);
        }

        /** the folder in the import of each set's maps: shared.map's, else its first map's */
        private Map<Integer, String> roots() {
            Map<Integer, String> roots = new LinkedHashMap<>();
            for (Map.Entry<String, Integer> file : staged.entrySet()) {
                if (file.getValue() != NONE && leaf(file.getKey()).equalsIgnoreCase("shared.map"))
                    roots.put(file.getValue(), parent(file.getKey()));
            }
            for (Map.Entry<String, Integer> file : staged.entrySet()) {
                if (file.getValue() != NONE && !roots.containsKey(file.getValue()))
                    roots.put(file.getValue(), parent(file.getKey()));
            }
            return roots;
        }

        /**
         * the staged files into their sets' folders, each below its set's
         * root as it was in the import (a file beside the maps goes with the
         * set whose root holds it, the nearest); adds what it did to imported
         * and skipped, a line a set
         */
        void place(List<String> imported, List<String> skipped) {
            if (fonts > 0)
                imported.add("Halo 2's fonts: " + fonts + (fonts == 1 ? " file, " : " files, ") + (fontBytes >> 20)
                    + " MB, in " + FONTS);
            if (staged.isEmpty())
                return;
            Map<Integer, String> roots = roots();
            for (Map.Entry<Integer, String> set : roots.entrySet()) {
                int kind = set.getKey();
                String root = set.getValue();
                File target = new File(dataRoot, folder(kind));
                List<String> files = new ArrayList<>();
                boolean level = new File(target, "shared.map").isFile() && hasHalo3Level(target);
                for (Map.Entry<String, Integer> file : staged.entrySet()) {
                    if (owner(file.getKey(), file.getValue(), roots) != kind)
                        continue;
                    files.add(file.getKey());
                    level |= file.getValue() == kind && HALO3_LEVELS.contains(leaf(file.getKey()).toLowerCase(Locale.ROOT));
                }
                if ((kind == HALO3_MCC || kind == HALO3_XBOX360) && !level) {
                    skipped.add(folder(kind) + ": none of Halo 3's own levels in it, so not Halo 3's maps");
                    continue;
                }
                int moved = 0;
                long bytes = 0;
                for (String path : files) {
                    String below = root.isEmpty() ? path : path.substring(root.length() + 1);
                    File from = new File(staging, path), to = new File(target, below);
                    File directory = to.getParentFile();
                    if (directory == null || (!directory.isDirectory() && !directory.mkdirs())
                            || (to.exists() && !to.delete()) || !from.renameTo(to)) {
                        skipped.add(folder(kind) + "/" + below + ": could not be written");
                        continue;
                    }
                    moved++;
                    bytes += sizes.get(path);
                }
                if (moved > 0)
                    imported.add(modeName(kind) + ": " + moved + (moved == 1 ? " file, " : " files, ") + (bytes >> 20)
                        + " MB, in " + folder(kind));
            }
            for (Map.Entry<String, Integer> file : staged.entrySet()) {
                if (roots.isEmpty() || owner(file.getKey(), file.getValue(), roots) == NONE) {
                    if (file.getValue() != NONE || file.getKey().toLowerCase(Locale.ROOT).endsWith(".dat"))
                        skipped.add(leaf(file.getKey()) + ": not beside any Halo 2 or Halo 3 maps");
                }
            }
            delete(staging);
        }

        /** the set a staged file goes with: a map's own; another's, the set whose root is nearest above it */
        private static int owner(String path, int kind, Map<Integer, String> roots) {
            if (kind != NONE)
                return roots.containsKey(kind) && under(path, roots.get(kind)) ? kind : NONE;
            int best = NONE, length = -1;
            for (Map.Entry<Integer, String> root : roots.entrySet()) {
                if (under(path, root.getValue()) && root.getValue().length() > length) {
                    best = root.getKey();
                    length = root.getValue().length();
                }
            }
            return best;
        }

        private static boolean under(String path, String root) {
            return root.isEmpty() || path.startsWith(root + "/");
        }
    }

    private static boolean hasHalo3Level(File folder) {
        String[] names = folder.list();
        if (names != null) {
            for (String name : names) {
                if (HALO3_LEVELS.contains(name.toLowerCase(Locale.ROOT)))
                    return true;
            }
        }
        return false;
    }

    static void delete(File file) {
        File[] children = file.listFiles();
        if (children != null)
            for (File child : children)
                delete(child);
        file.delete();
    }
}

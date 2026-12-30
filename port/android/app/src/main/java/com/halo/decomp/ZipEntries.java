package com.halo.decomp;

import java.io.IOException;
import java.io.InputStream;
import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import java.nio.channels.FileChannel;
import java.nio.charset.StandardCharsets;
import java.util.zip.Inflater;
import java.util.zip.InflaterInputStream;
import java.util.zip.ZipException;

/**
 * A .zip's files, found by its central directory (at its end) rather than by
 * reading it from the start, for the map import (MapImporter). Java's
 * ZipInputStream reads from the start and can't read a zip written as a
 * stream: one whose stored (uncompressed) files have their sizes after their
 * data (a data descriptor), as some tools and phones write them. The
 * central directory has every file's size and place, so any zip reads.
 *
 * Files stored or deflated, and Zip64's larger sizes and places. An
 * encrypted file, or one compressed another way, is named by the exception
 * its open throws.
 */
final class ZipEntries {
    private static final int END_SIGNATURE = 0x06054b50;
    private static final int END_SIZE = 22;
    private static final int ZIP64_LOCATOR_SIGNATURE = 0x07064b50;
    private static final int ZIP64_LOCATOR_SIZE = 20;
    private static final int ZIP64_END_SIGNATURE = 0x06064b50;
    private static final int ZIP64_END_SIZE = 56;
    private static final int CENTRAL_SIGNATURE = 0x02014b50;
    private static final int CENTRAL_SIZE = 46;
    private static final int LOCAL_SIGNATURE = 0x04034b50;
    private static final int LOCAL_SIZE = 30;
    private static final int ZIP64_EXTRA = 0x0001;
    private static final long NOT_32_BITS = 0xFFFFFFFFL;
    /** the most a central directory may be (a zip of a few thousand files is well under it) */
    private static final long MAXIMUM_DIRECTORY = 64L << 20;

    private ZipEntries() {
    }

    /** a file's data, opened when it is wanted */
    interface Source {
        InputStream open() throws IOException;
    }

    interface Visitor {
        void entry(String name, boolean directory, Source source) throws IOException;
    }

    /**
     * Each of the zip's files, in the central directory's order, to visitor.
     * Throws ZipException when the zip itself can't be read.
     */
    static void read(FileChannel channel, Visitor visitor) throws IOException {
        long size = channel.size();
        if (size < END_SIZE)
            throw new ZipException("too small for a zip");
        // (the end record, after which only a comment of up to 64 KB comes)
        int tail = (int) Math.min(size, END_SIZE + 0xFFFF + ZIP64_LOCATOR_SIZE);
        ByteBuffer end = readAt(channel, size - tail, tail);
        int at = -1;
        for (int i = tail - END_SIZE; i >= 0; i--) {
            if (end.getInt(i) == END_SIGNATURE) {
                at = i;
                break;
            }
        }
        if (at < 0)
            throw new ZipException("no zip directory");
        long count = end.getShort(at + 10) & 0xFFFF;
        long directorySize = end.getInt(at + 12) & NOT_32_BITS;
        long directoryOffset = end.getInt(at + 16) & NOT_32_BITS;
        if (count == 0xFFFF || directorySize == NOT_32_BITS || directoryOffset == NOT_32_BITS) {
            if (at >= ZIP64_LOCATOR_SIZE && end.getInt(at - ZIP64_LOCATOR_SIZE) == ZIP64_LOCATOR_SIGNATURE) {
                long record = end.getLong(at - ZIP64_LOCATOR_SIZE + 8);
                if (record < 0 || record > size - ZIP64_END_SIZE)
                    throw new ZipException("a damaged zip directory");
                ByteBuffer zip64 = readAt(channel, record, ZIP64_END_SIZE);
                if (zip64.getInt(0) != ZIP64_END_SIGNATURE)
                    throw new ZipException("a damaged zip directory");
                count = zip64.getLong(32);
                directorySize = zip64.getLong(40);
                directoryOffset = zip64.getLong(48);
            }
        }
        if (count < 0 || directorySize < 0 || directorySize > MAXIMUM_DIRECTORY || directoryOffset < 0
                || directoryOffset > size - directorySize)
            throw new ZipException("a damaged zip directory");

        ByteBuffer directory = readAt(channel, directoryOffset, (int) directorySize);
        int position = 0;
        for (long index = 0; index < count; index++) {
            if (position + CENTRAL_SIZE > directory.limit() || directory.getInt(position) != CENTRAL_SIGNATURE)
                throw new ZipException("a damaged zip directory");
            int flags = directory.getShort(position + 8) & 0xFFFF;
            int method = directory.getShort(position + 10) & 0xFFFF;
            long compressed = directory.getInt(position + 20) & NOT_32_BITS;
            long uncompressed = directory.getInt(position + 24) & NOT_32_BITS;
            int nameLength = directory.getShort(position + 28) & 0xFFFF;
            int extraLength = directory.getShort(position + 30) & 0xFFFF;
            int commentLength = directory.getShort(position + 32) & 0xFFFF;
            long local = directory.getInt(position + 42) & NOT_32_BITS;
            int next = position + CENTRAL_SIZE + nameLength + extraLength + commentLength;
            if (next > directory.limit())
                throw new ZipException("a damaged zip directory");

            byte[] nameBytes = new byte[nameLength];
            directory.position(position + CENTRAL_SIZE);
            directory.get(nameBytes);
            // (bit 11: the name is UTF-8; else the old DOS code page, the same for plain names)
            String name = new String(nameBytes, (flags & 0x800) != 0 ? StandardCharsets.UTF_8
                : StandardCharsets.ISO_8859_1);

            // (Zip64's extra field: the sizes and place too large for 32 bits, in this order)
            int extra = position + CENTRAL_SIZE + nameLength;
            for (int field = extra; field + 4 <= extra + extraLength; ) {
                int id = directory.getShort(field) & 0xFFFF;
                int length = directory.getShort(field + 2) & 0xFFFF;
                int value = field + 4;
                if (id == ZIP64_EXTRA) {
                    if (uncompressed == NOT_32_BITS && value + 8 <= field + 4 + length) {
                        uncompressed = directory.getLong(value);
                        value += 8;
                    }
                    if (compressed == NOT_32_BITS && value + 8 <= field + 4 + length) {
                        compressed = directory.getLong(value);
                        value += 8;
                    }
                    if (local == NOT_32_BITS && value + 8 <= field + 4 + length)
                        local = directory.getLong(value);
                    break;
                }
                field += 4 + length;
            }
            position = next;

            final long dataSize = compressed, header = local;
            final boolean encrypted = (flags & 1) != 0;
            final int compression = method;
            boolean isDirectory = name.endsWith("/") || name.endsWith("\\");
            visitor.entry(name, isDirectory, () -> open(channel, size, header, dataSize, compression, encrypted));
        }
    }

    private static InputStream open(FileChannel channel, long size, long header, long compressed, int method,
            boolean encrypted) throws IOException {
        if (encrypted)
            throw new ZipException("it has a password");
        if (method != 0 && method != 8)
            throw new ZipException("compressed in a way this can't read (method " + method + ")");
        if (header < 0 || header > size - LOCAL_SIZE)
            throw new ZipException("a damaged zip");
        ByteBuffer local = readAt(channel, header, LOCAL_SIZE);
        if (local.getInt(0) != LOCAL_SIGNATURE)
            throw new ZipException("a damaged zip");
        long data = header + LOCAL_SIZE + (local.getShort(26) & 0xFFFF) + (local.getShort(28) & 0xFFFF);
        if (compressed < 0 || data > size || compressed > size - data)
            throw new ZipException("a damaged zip");
        if (method == 0)
            return new Part(channel, data, compressed, false);
        // (raw deflate wants a byte past its end, as java.util.zip.ZipFile gives it)
        Inflater inflater = new Inflater(true);
        return new InflaterInputStream(new Part(channel, data, compressed, true), inflater, 1 << 16) {
            private boolean closed;

            @Override
            public void close() throws IOException {
                if (!closed) {
                    closed = true;
                    inflater.end();
                }
                super.close();
            }
        };
    }

    private static ByteBuffer readAt(FileChannel channel, long position, int length) throws IOException {
        ByteBuffer buffer = ByteBuffer.allocate(length).order(ByteOrder.LITTLE_ENDIAN);
        while (buffer.hasRemaining()) {
            int read = channel.read(buffer, position + buffer.position());
            if (read < 0)
                throw new ZipException("the zip ends early");
        }
        buffer.flip();
        return buffer;
    }

    /** a part of the file, read in place (with one zero byte after it, padded) */
    private static final class Part extends InputStream {
        private final FileChannel channel;
        private long position;
        private long left;
        private boolean pad;

        Part(FileChannel channel, long position, long length, boolean pad) {
            this.channel = channel;
            this.position = position;
            this.left = length;
            this.pad = pad;
        }

        @Override
        public int read() throws IOException {
            byte[] one = new byte[1];
            return read(one, 0, 1) == 1 ? one[0] & 0xFF : -1;
        }

        @Override
        public int read(byte[] bytes, int offset, int length) throws IOException {
            if (length == 0)
                return 0;
            if (left == 0) {
                if (!pad)
                    return -1;
                pad = false;
                bytes[offset] = 0;
                return 1;
            }
            int wanted = (int) Math.min(length, left);
            int read = channel.read(ByteBuffer.wrap(bytes, offset, wanted), position);
            if (read < 0)
                throw new ZipException("the zip ends early");
            position += read;
            left -= read;
            return read;
        }
    }
}

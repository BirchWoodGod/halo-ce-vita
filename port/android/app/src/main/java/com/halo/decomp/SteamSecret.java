/*
 * SPDX-FileCopyrightText: Milenko x Horrible Dev
 * SPDX-License-Identifier: MIT
 */
package com.halo.decomp;

import android.content.Context;
import android.security.keystore.KeyGenParameterSpec;
import android.security.keystore.KeyProperties;
import android.util.Log;

import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.nio.charset.StandardCharsets;
import java.security.KeyStore;
import java.security.MessageDigest;
import java.util.Arrays;

import javax.crypto.Cipher;
import javax.crypto.KeyGenerator;
import javax.crypto.SecretKey;
import javax.crypto.spec.GCMParameterSpec;

/**
 * The game's Steam sign-in on the phone (port/android/native64/android64_steam_secret.c):
 * the token sealed with AES-GCM by a key made in the Android Keystore (it
 * never leaves the Keystore), written in the app's private storage, which
 * no other app and no file manager can read, and which Android doesn't back
 * up (noBackupFilesDir). The data folder the game shares with the player's
 * file manager never holds it. Signing out deletes the sealed file and the
 * key. The token is never logged.
 */
final class SteamSecret {
    private static final String TAG = "SteamSecret";
    private static final String KEYSTORE = "AndroidKeyStore";
    private static final String KEY = "chupathingy_steam_link";
    private static final String FOLDER = "steam_link";
    private static final int IV_SIZE = 12, TAG_BITS = 128, MOST = 16384;

    private SteamSecret() {
    }

    /** the sealed file for an account (its name hashed: the file's name says nothing) */
    private static File file(Context context, String account) throws Exception {
        byte[] hash = MessageDigest.getInstance("SHA-256").digest(account.getBytes(StandardCharsets.UTF_8));
        StringBuilder name = new StringBuilder();
        for (int i = 0; i < 16; i++)
            name.append(String.format("%02x", hash[i] & 0xFF));
        return new File(new File(context.getNoBackupFilesDir(), FOLDER), name + ".sealed");
    }

    private static SecretKey key(boolean make) throws Exception {
        KeyStore store = KeyStore.getInstance(KEYSTORE);
        store.load(null);
        if (store.containsAlias(KEY))
            return (SecretKey) store.getKey(KEY, null);
        if (!make)
            return null;
        KeyGenerator generator = KeyGenerator.getInstance(KeyProperties.KEY_ALGORITHM_AES, KEYSTORE);
        generator.init(new KeyGenParameterSpec.Builder(KEY, KeyProperties.PURPOSE_ENCRYPT | KeyProperties.PURPOSE_DECRYPT)
            .setBlockModes(KeyProperties.BLOCK_MODE_GCM)
            .setEncryptionPaddings(KeyProperties.ENCRYPTION_PADDING_NONE)
            .setKeySize(256)
            .build());
        return generator.generateKey();
    }

    /** the token sealed and written (a new file renamed over the old); false if anything refused */
    static synchronized boolean put(Context context, String account, byte[] token) {
        byte[] sealed = null;
        try {
            Cipher cipher = Cipher.getInstance("AES/GCM/NoPadding");
            cipher.init(Cipher.ENCRYPT_MODE, key(true));
            byte[] iv = cipher.getIV();
            if (iv == null || iv.length != IV_SIZE)
                return false;
            byte[] body = cipher.doFinal(token);
            sealed = new byte[IV_SIZE + body.length];
            System.arraycopy(iv, 0, sealed, 0, IV_SIZE);
            System.arraycopy(body, 0, sealed, IV_SIZE, body.length);
            File target = file(context, account);
            File folder = target.getParentFile();
            if (folder == null || (!folder.isDirectory() && !folder.mkdirs()))
                return false;
            File fresh = new File(folder, target.getName() + ".new");
            try (FileOutputStream output = new FileOutputStream(fresh)) {
                output.write(sealed);
                output.getFD().sync();
            }
            if (!fresh.renameTo(target)) {
                fresh.delete();
                return false;
            }
            return true;
        } catch (Exception e) {
            Log.w(TAG, "the Keystore refused the Steam sign-in: " + e.getClass().getSimpleName());
            return false;
        } finally {
            Arrays.fill(token, (byte) 0);
        }
    }

    /** the token, or null when there is none (or it can't be opened: the key gone, the file changed) */
    static synchronized byte[] get(Context context, String account) {
        try {
            File target = file(context, account);
            if (!target.isFile() || target.length() <= IV_SIZE || target.length() > MOST)
                return null;
            SecretKey key = key(false);
            if (key == null)
                return null;
            byte[] sealed;
            try (InputStream input = new FileInputStream(target)) {
                ByteArrayOutputStream read = new ByteArrayOutputStream();
                byte[] buffer = new byte[4096];
                for (int size; (size = input.read(buffer)) > 0; )
                    read.write(buffer, 0, size);
                sealed = read.toByteArray();
            }
            Cipher cipher = Cipher.getInstance("AES/GCM/NoPadding");
            cipher.init(Cipher.DECRYPT_MODE, key, new GCMParameterSpec(TAG_BITS, sealed, 0, IV_SIZE));
            return cipher.doFinal(sealed, IV_SIZE, sealed.length - IV_SIZE);
        } catch (IOException e) {
            return null;
        } catch (Exception e) {
            Log.w(TAG, "the Steam sign-in could not be opened: " + e.getClass().getSimpleName());
            return null;
        }
    }

    /** the sealed file deleted, and the key with it */
    static synchronized void delete(Context context, String account) {
        try {
            File target = file(context, account);
            target.delete();
            File[] left = target.getParentFile() != null ? target.getParentFile().listFiles() : null;
            if (left == null || left.length == 0) {
                KeyStore store = KeyStore.getInstance(KEYSTORE);
                store.load(null);
                if (store.containsAlias(KEY))
                    store.deleteEntry(KEY);
            }
        } catch (Exception e) {
            Log.w(TAG, "the Steam sign-in could not be deleted: " + e.getClass().getSimpleName());
        }
    }
}

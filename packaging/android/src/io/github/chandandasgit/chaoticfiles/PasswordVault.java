package io.github.chandandasgit.chaoticfiles;

import android.content.Context;
import android.content.SharedPreferences;
import android.security.keystore.KeyGenParameterSpec;
import android.security.keystore.KeyProperties;
import android.util.Base64;
import java.nio.charset.StandardCharsets;
import java.security.GeneralSecurityException;
import java.security.KeyStore;
import java.util.Arrays;
import javax.crypto.Cipher;
import javax.crypto.KeyGenerator;
import javax.crypto.SecretKey;
import javax.crypto.spec.GCMParameterSpec;

/** Server passwords, encrypted with a key that never leaves Android's Keystore. */
final class PasswordVault {
    private static final String KEY = "servers";
    private static final int IV_BYTES = 12;

    private PasswordVault() {}

    private static SharedPreferences file(Context context) {
        return context.getSharedPreferences("passwords", Context.MODE_PRIVATE);
    }

    private static SecretKey key() throws GeneralSecurityException, java.io.IOException {
        final KeyStore store = KeyStore.getInstance("AndroidKeyStore");
        store.load(null);
        final SecretKey known = (SecretKey) store.getKey(KEY, null);
        if (known != null) return known;
        final KeyGenerator maker = KeyGenerator.getInstance(KeyProperties.KEY_ALGORITHM_AES, "AndroidKeyStore");
        maker.init(new KeyGenParameterSpec.Builder(KEY, KeyProperties.PURPOSE_ENCRYPT | KeyProperties.PURPOSE_DECRYPT)
                .setBlockModes(KeyProperties.BLOCK_MODE_GCM)
                .setEncryptionPaddings(KeyProperties.ENCRYPTION_PADDING_NONE)
                .setKeySize(256).build());
        return maker.generateKey();
    }

    static synchronized boolean save(Context context, String address, String password) {
        try {
            final Cipher cipher = Cipher.getInstance("AES/GCM/NoPadding");
            cipher.init(Cipher.ENCRYPT_MODE, key());
            cipher.updateAAD(address.getBytes(StandardCharsets.UTF_8));
            final byte[] secret = cipher.doFinal(password.getBytes(StandardCharsets.UTF_8));
            final byte[] iv = cipher.getIV();
            final byte[] all = Arrays.copyOf(iv, iv.length + secret.length);
            System.arraycopy(secret, 0, all, iv.length, secret.length);
            return file(context).edit().putString(address, Base64.encodeToString(all, Base64.NO_WRAP)).commit();
        } catch (GeneralSecurityException | java.io.IOException | RuntimeException problem) {
            return false;
        }
    }

    static synchronized String load(Context context, String address) {
        final String saved = file(context).getString(address, null);
        if (saved == null) return "";
        try {
            final byte[] all = Base64.decode(saved, Base64.NO_WRAP);
            final Cipher cipher = Cipher.getInstance("AES/GCM/NoPadding");
            cipher.init(Cipher.DECRYPT_MODE, key(), new GCMParameterSpec(128, all, 0, IV_BYTES));
            cipher.updateAAD(address.getBytes(StandardCharsets.UTF_8));
            return new String(cipher.doFinal(all, IV_BYTES, all.length - IV_BYTES), StandardCharsets.UTF_8);
        } catch (GeneralSecurityException | java.io.IOException | RuntimeException problem) {
            return "";
        }
    }

    static synchronized void clear(Context context, String address) {
        file(context).edit().remove(address).commit();
    }
}

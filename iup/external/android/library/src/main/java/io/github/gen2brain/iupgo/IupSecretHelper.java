package io.github.gen2brain.iupgo;

import android.security.keystore.KeyGenParameterSpec;
import android.security.keystore.KeyProperties;
import android.util.AtomicFile;
import android.util.Base64;

import androidx.annotation.Keep;

import java.io.File;
import java.io.FileInputStream;
import java.io.FileNotFoundException;
import java.io.FileOutputStream;
import java.nio.charset.StandardCharsets;
import java.security.KeyStore;
import java.security.SecureRandom;
import java.util.Arrays;
import java.util.Properties;

import javax.crypto.AEADBadTagException;
import javax.crypto.Cipher;
import javax.crypto.KeyGenerator;
import javax.crypto.SecretKey;
import javax.crypto.spec.GCMParameterSpec;

public final class IupSecretHelper
{
    private static final int OK = 0;
    private static final int NOTFOUND = 1;
    private static final int UNSUPPORTED = 3;
    private static final int FAILED = 4;

    private static final String KEYSTORE = "AndroidKeyStore";
    private static final String ALIAS = "iup-secret";
    private static final String FILE = "iup-secret";
    private static final int IV_SIZE = 12;
    private static final int TAG_BITS = 128;
    private static final int MASTER_SIZE = 32;

    private static Object[] result(int status, byte[] data, String message)
    {
        return new Object[] { status, data, message };
    }

    private static Object[] failure(Exception e)
    {
        String message = e.getMessage();
        return result(FAILED, null, message != null ? e.getClass().getSimpleName() + ": " + message : e.getClass().getSimpleName());
    }

    private static AtomicFile file()
    {
        IupApplication app = IupApplication.getIupApplication();
        return app == null ? null : new AtomicFile(new File(app.getNoBackupFilesDir(), FILE));
    }

    private static Properties read(AtomicFile file) throws Exception
    {
        Properties props = new Properties();
        try (FileInputStream in = file.openRead())
        {
            props.load(in);
        }
        catch (FileNotFoundException e)
        {
            return props;
        }
        return props;
    }

    private static void write(AtomicFile file, Properties props) throws Exception
    {
        FileOutputStream out = file.startWrite();
        try
        {
            props.store(out, null);
            file.finishWrite(out);
        }
        catch (Exception e)
        {
            file.failWrite(out);
            throw e;
        }
    }

    private static String encode(String text)
    {
        return Base64.encodeToString(text.getBytes(StandardCharsets.UTF_8), Base64.NO_WRAP | Base64.URL_SAFE);
    }

    private static String itemName(String service, String account)
    {
        return "item:" + encode(service) + ":" + encode(account);
    }

    private static String masterName(String app)
    {
        return "master:" + encode(app);
    }

    private static SecretKey key() throws Exception
    {
        KeyStore store = KeyStore.getInstance(KEYSTORE);
        store.load(null);

        KeyStore.Entry entry = store.getEntry(ALIAS, null);
        if (entry instanceof KeyStore.SecretKeyEntry)
            return ((KeyStore.SecretKeyEntry)entry).getSecretKey();

        KeyGenerator generator = KeyGenerator.getInstance(KeyProperties.KEY_ALGORITHM_AES, KEYSTORE);
        generator.init(new KeyGenParameterSpec.Builder(ALIAS, KeyProperties.PURPOSE_ENCRYPT | KeyProperties.PURPOSE_DECRYPT)
            .setBlockModes(KeyProperties.BLOCK_MODE_GCM)
            .setEncryptionPaddings(KeyProperties.ENCRYPTION_PADDING_NONE)
            .setKeySize(256)
            .build());
        return generator.generateKey();
    }

    private static String seal(String name, byte[] data) throws Exception
    {
        Cipher cipher = Cipher.getInstance("AES/GCM/NoPadding");
        cipher.init(Cipher.ENCRYPT_MODE, key());
        cipher.updateAAD(name.getBytes(StandardCharsets.UTF_8));
        byte[] sealed = cipher.doFinal(data);
        byte[] iv = cipher.getIV();

        byte[] out = new byte[iv.length + sealed.length];
        System.arraycopy(iv, 0, out, 0, iv.length);
        System.arraycopy(sealed, 0, out, iv.length, sealed.length);
        return Base64.encodeToString(out, Base64.NO_WRAP);
    }

    private static byte[] unseal(String name, String value) throws Exception
    {
        byte[] in = Base64.decode(value, Base64.NO_WRAP);
        if (in.length < IV_SIZE)
            throw new AEADBadTagException("the stored secret is damaged");

        Cipher cipher = Cipher.getInstance("AES/GCM/NoPadding");
        cipher.init(Cipher.DECRYPT_MODE, key(), new GCMParameterSpec(TAG_BITS, in, 0, IV_SIZE));
        cipher.updateAAD(name.getBytes(StandardCharsets.UTF_8));
        return cipher.doFinal(in, IV_SIZE, in.length - IV_SIZE);
    }

    private static Object[] load(AtomicFile file, Properties props, String name) throws Exception
    {
        String value = props.getProperty(name);
        if (value == null)
            return result(NOTFOUND, null, "not found");

        try
        {
            return result(OK, unseal(name, value), null);
        }
        catch (AEADBadTagException e)
        {
            props.remove(name);
            write(file, props);
            return result(NOTFOUND, null, "not found");
        }
    }

    @Keep
    public static synchronized Object[] store(String service, String account, byte[] data)
    {
        AtomicFile file = file();
        if (file == null)
            return result(UNSUPPORTED, null, "no application context");

        String name = itemName(service, account);
        try
        {
            Properties props = read(file);
            props.setProperty(name, seal(name, data));
            write(file, props);
            return result(OK, null, null);
        }
        catch (Exception e)
        {
            return failure(e);
        }
        finally
        {
            if (data != null)
                Arrays.fill(data, (byte)0);
        }
    }

    @Keep
    public static synchronized Object[] retrieve(String service, String account)
    {
        AtomicFile file = file();
        if (file == null)
            return result(UNSUPPORTED, null, "no application context");

        try
        {
            return load(file, read(file), itemName(service, account));
        }
        catch (Exception e)
        {
            return failure(e);
        }
    }

    @Keep
    public static synchronized Object[] remove(String service, String account)
    {
        AtomicFile file = file();
        if (file == null)
            return result(UNSUPPORTED, null, "no application context");

        String name = itemName(service, account);
        try
        {
            Properties props = read(file);
            if (props.remove(name) == null)
                return result(NOTFOUND, null, "not found");
            write(file, props);
            return result(OK, null, null);
        }
        catch (Exception e)
        {
            return failure(e);
        }
    }

    @Keep
    public static synchronized Object[] master(String app)
    {
        AtomicFile file = file();
        if (file == null)
            return result(UNSUPPORTED, null, "no application context");

        String name = masterName(app);
        byte[] fresh = null;
        try
        {
            Properties props = read(file);
            Object[] found = load(file, props, name);
            if ((Integer)found[0] == OK)
            {
                byte[] data = (byte[])found[1];
                if (data.length != MASTER_SIZE)
                {
                    Arrays.fill(data, (byte)0);
                    return result(FAILED, null, "the stored master secret of \"" + app + "\" has " + data.length + " bytes");
                }
                return found;
            }

            fresh = new byte[MASTER_SIZE];
            new SecureRandom().nextBytes(fresh);
            props.setProperty(name, seal(name, fresh));
            write(file, props);
            return result(OK, fresh, null);
        }
        catch (Exception e)
        {
            if (fresh != null)
                Arrays.fill(fresh, (byte)0);
            return failure(e);
        }
    }
}

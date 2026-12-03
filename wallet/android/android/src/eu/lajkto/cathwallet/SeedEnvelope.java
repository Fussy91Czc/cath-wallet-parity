package eu.lajkto.cathwallet;

import java.nio.ByteBuffer;
import java.nio.charset.StandardCharsets;
import java.security.GeneralSecurityException;
import java.security.SecureRandom;
import java.util.Arrays;
import javax.crypto.Cipher;
import javax.crypto.SecretKeyFactory;
import javax.crypto.spec.GCMParameterSpec;
import javax.crypto.spec.PBEKeySpec;
import javax.crypto.spec.SecretKeySpec;

/** Version 1: fixed PBKDF2-HMAC-SHA256, 16-byte salt, 12-byte GCM nonce,
 * authenticated header and a 16-byte authentication tag. Portable across devices. */
public final class SeedEnvelope {
    private static final byte[] MAGIC="CATHNFC1".getBytes(StandardCharsets.US_ASCII);
    private static final int HEADER=8+16+12;
    private static Cipher cipher(int mode,char[] pass,byte[] header) throws GeneralSecurityException {
        PBEKeySpec kdf=new PBEKeySpec(pass,Arrays.copyOfRange(header,8,24),600000,256);
        byte[] key=null;
        try {
            key=SecretKeyFactory.getInstance("PBKDF2WithHmacSHA256").generateSecret(kdf).getEncoded();
            Cipher c=Cipher.getInstance("AES/GCM/NoPadding");
            c.init(mode,new SecretKeySpec(key,"AES"),new GCMParameterSpec(128,header,24,12));
            c.updateAAD(header);return c;
        } finally {kdf.clearPassword();if(key!=null)Arrays.fill(key,(byte)0);}
    }
    public static byte[] seal(char[] pass,byte[] words) throws GeneralSecurityException {
        if(pass.length<12||words.length==0||words.length>1024)throw new GeneralSecurityException();
        byte[] header=new byte[HEADER];new SecureRandom().nextBytes(header);
        System.arraycopy(MAGIC,0,header,0,MAGIC.length);
        byte[] payload=cipher(Cipher.ENCRYPT_MODE,pass,header).doFinal(words);
        return ByteBuffer.allocate(HEADER+payload.length).put(header).put(payload).array();
    }
    public static byte[] open(char[] pass,byte[] data) throws GeneralSecurityException {
        if(data.length<=HEADER+16||data.length>HEADER+1024+16||!Arrays.equals(Arrays.copyOf(data,8),MAGIC))throw new GeneralSecurityException();
        return cipher(Cipher.DECRYPT_MODE,pass,Arrays.copyOf(data,HEADER)).doFinal(data,HEADER,data.length-HEADER);
    }
}

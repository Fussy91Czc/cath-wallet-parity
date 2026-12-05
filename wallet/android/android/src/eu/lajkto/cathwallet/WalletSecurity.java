package eu.lajkto.cathwallet;

import android.app.AlertDialog;
import android.content.Context;
import android.content.Intent;
import android.provider.Settings;
import android.hardware.biometrics.BiometricManager;
import android.hardware.biometrics.BiometricPrompt;
import android.hardware.fingerprint.FingerprintManager;
import android.nfc.*;
import android.nfc.tech.Ndef;
import android.os.Build;
import android.os.CancellationSignal;
import android.os.Handler;
import android.os.Looper;
import android.security.keystore.*;
import android.util.Base64;
import java.nio.charset.StandardCharsets;
import java.security.KeyStore;
import java.util.Arrays;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;
import javax.crypto.*;
import javax.crypto.spec.GCMParameterSpec;
import static eu.lajkto.cathwallet.WalletExtras.*;

public final class WalletSecurity {
    private static final String MIME="application/vnd.lajkto.cath-seed";
    private static final Handler ui=new Handler(Looper.getMainLooper());
    private static final ExecutorService io=Executors.newSingleThreadExecutor();
    private static volatile long generation;
    private static volatile AlertDialog dialog;
    private static CancellationSignal prompt;
    private static String key(String book){return "cath.bio."+book;}
    private static int flags(){return Base64.NO_WRAP;}
    public static int state() {
        CathActivity a = activity();
        if (a == null) return BiometricManager.BIOMETRIC_ERROR_HW_UNAVAILABLE;
        if (Build.VERSION.SDK_INT >= 29) {
            BiometricManager manager = a.getSystemService(BiometricManager.class);
            if (manager == null) return BiometricManager.BIOMETRIC_ERROR_NO_HARDWARE;
            if (Build.VERSION.SDK_INT >= 30)
                return manager.canAuthenticate(BiometricManager.Authenticators.BIOMETRIC_STRONG);
            return manager.canAuthenticate();
        }
        FingerprintManager m = a.getSystemService(FingerprintManager.class);
        if (m == null || !m.isHardwareDetected()) return BiometricManager.BIOMETRIC_ERROR_NO_HARDWARE;
        return m.hasEnrolledFingerprints() ? BiometricManager.BIOMETRIC_SUCCESS : BiometricManager.BIOMETRIC_ERROR_NONE_ENROLLED;
    }
    public static void openEnrollment() {
        CathActivity a = activity();
        if (a == null) return;
        a.runOnUiThread(() -> {
            Intent settings = new Intent(Settings.ACTION_SECURITY_SETTINGS);
            if (Build.VERSION.SDK_INT >= 30) {
                Intent enroll = new Intent(Settings.ACTION_BIOMETRIC_ENROLL).putExtra(
                    Settings.EXTRA_BIOMETRIC_AUTHENTICATORS_ALLOWED, BiometricManager.Authenticators.BIOMETRIC_STRONG);
                if (enroll.resolveActivity(a.getPackageManager()) != null) settings = enroll;
            }
            try { a.startActivity(settings); }
            catch (android.content.ActivityNotFoundException ex) { a.startActivity(new Intent(Settings.ACTION_SETTINGS)); }
        });
    }
    public static boolean enrolled(String book){CathActivity a=activity();return a!=null&&prefs(a).contains(key(book)+".cipher");}
    public static void forget(String book){
        CathActivity a=activity();if(a==null)return;
        try{KeyStore ks=KeyStore.getInstance("AndroidKeyStore");ks.load(null);ks.deleteEntry(key(book));}catch(Exception ignored){}
        prefs(a).edit().remove(key(book)+".cipher").remove(key(book)+".iv").apply();event("settings","","");
    }
    public static void biometric(String book, String password, boolean enroll) {
        CathActivity a = activity();
        if (a == null) return;
        a.runOnUiThread(() -> {
            if (state() != BiometricManager.BIOMETRIC_SUCCESS) {
                message("Ověř biometrii v nastavení telefonu.", "Check biometrics in your phone settings.", "Biometrie in den Telefoneinstellungen prüfen.");
                return;
            }
            if (prompt != null) prompt.cancel();
            final CancellationSignal current = new CancellationSignal();
            prompt = current;
            try {
                KeyStore ks = KeyStore.getInstance("AndroidKeyStore");
                ks.load(null);
                Cipher cipher = Cipher.getInstance("AES/GCM/NoPadding");
                if (enroll) {
                    if (enrolled(book)) { prompt = null; return; }
                    KeyGenParameterSpec.Builder spec = new KeyGenParameterSpec.Builder(key(book),
                        KeyProperties.PURPOSE_ENCRYPT | KeyProperties.PURPOSE_DECRYPT)
                        .setBlockModes(KeyProperties.BLOCK_MODE_GCM).setEncryptionPaddings(KeyProperties.ENCRYPTION_PADDING_NONE)
                        .setKeySize(256).setUserAuthenticationRequired(true).setInvalidatedByBiometricEnrollment(true);
                    if (Build.VERSION.SDK_INT >= 30) spec.setUserAuthenticationParameters(0, KeyProperties.AUTH_BIOMETRIC_STRONG);
                    else spec.setUserAuthenticationValidityDurationSeconds(-1);
                    KeyGenerator gen = KeyGenerator.getInstance(KeyProperties.KEY_ALGORITHM_AES, "AndroidKeyStore");
                    gen.init(spec.build());
                    cipher.init(Cipher.ENCRYPT_MODE, gen.generateKey());
                } else {
                    byte[] iv = Base64.decode(prefs(a).getString(key(book) + ".iv", ""), flags());
                    cipher.init(Cipher.DECRYPT_MODE, ks.getKey(key(book), null), new GCMParameterSpec(128, iv));
                }
                if (Build.VERSION.SDK_INT < 28) {
                    legacyPrompt(a, book, password, enroll, cipher, current);
                    return;
                }
                BiometricPrompt.Builder builder = new BiometricPrompt.Builder(a)
                    .setTitle(enroll ? text("Zapnutí biometrie CATH", "Enable CATH biometrics", "CATH-Biometrie aktivieren")
                                     : text("Odemknutí CATH", "Unlock CATH", "CATH entsperren"))
                    .setNegativeButton(text("Zpět", "Cancel", "Abbrechen"), a.getMainExecutor(), (d,w) -> current.cancel());
                if (Build.VERSION.SDK_INT >= 30) builder.setAllowedAuthenticators(BiometricManager.Authenticators.BIOMETRIC_STRONG);
                builder.build().authenticate(new BiometricPrompt.CryptoObject(cipher), current, a.getMainExecutor(),
                    new BiometricPrompt.AuthenticationCallback() {
                        @Override public void onAuthenticationError(int code, CharSequence reason) { bioError(current, book, reason); }
                        @Override public void onAuthenticationSucceeded(BiometricPrompt.AuthenticationResult result) {
                            if (result.getCryptoObject() != null)
                                finishBio(a, book, password, enroll, current, result.getCryptoObject().getCipher());
                        }
                    });
            } catch (Exception ex) { if (prompt == current) prompt = null; failedBio(); }
        });
    }
    private static void bioError(CancellationSignal current, String book, CharSequence reason) {
        if (prompt != current) return;
        prompt = null;
        if (!current.isCanceled()) event("status", book, reason.toString());
    }
    private static void legacyPrompt(CathActivity a, String book, String password, boolean enroll, Cipher cipher, CancellationSignal current) {
        AlertDialog dialog = new AlertDialog.Builder(a).setTitle("CATH Wallet")
            .setMessage(text("Přilož prst ke čtečce.", "Touch the fingerprint sensor.", "Finger auf den Sensor legen."))
            .setNegativeButton(android.R.string.cancel, (d, w) -> current.cancel()).create();
        dialog.setOnCancelListener(d -> current.cancel());
        dialog.show();
        a.getSystemService(FingerprintManager.class).authenticate(new FingerprintManager.CryptoObject(cipher), current, 0,
            new FingerprintManager.AuthenticationCallback() {
                @Override public void onAuthenticationError(int code, CharSequence reason) {
                    dialog.dismiss();
                    bioError(current, book, reason);
                }
                @Override public void onAuthenticationSucceeded(FingerprintManager.AuthenticationResult result) {
                    dialog.dismiss();
                    if (result.getCryptoObject() != null)
                        finishBio(a, book, password, enroll, current, result.getCryptoObject().getCipher());
                }
            }, ui);
    }
    private static void finishBio(CathActivity a, String book, String password, boolean enroll, CancellationSignal current, Cipher authenticated) {
        if (prompt != current || current.isCanceled()) return;
        prompt = null;
        byte[] bytes = null;
        try {
            authenticated.updateAAD(book.getBytes(StandardCharsets.UTF_8));
            if (enroll) {
                bytes = password.getBytes(StandardCharsets.UTF_8);
                byte[] encrypted = authenticated.doFinal(bytes);
                boolean saved = prefs(a).edit().putString(key(book) + ".cipher", Base64.encodeToString(encrypted, flags()))
                    .putString(key(book) + ".iv", Base64.encodeToString(authenticated.getIV(), flags())).commit();
                if (saved) event("bioEnabled", book, ""); else failedBio();
            } else {
                bytes = authenticated.doFinal(Base64.decode(prefs(a).getString(key(book) + ".cipher", ""), flags()));
                event("unlock", book, new String(bytes, StandardCharsets.UTF_8));
            }
        } catch (Exception e) { failedBio(); }
        finally { if (bytes != null) Arrays.fill(bytes, (byte)0); }
    }
    private static void failedBio(){message("Použij heslo peněženky. Biometrii můžeš znovu nastavit.","Use your wallet password and set up biometrics again.","Wallet-Passwort verwenden und Biometrie erneut einrichten.");}
    public static boolean hasNfc(){CathActivity a=activity();return a!=null&&NfcAdapter.getDefaultAdapter(a)!=null;}
    public static void cancel(){
        CathActivity a=activity();if(a==null)return;
        a.runOnUiThread(()->{if(prompt!=null){prompt.cancel();prompt=null;}endCard(a);});
    }
    private static void endCard(CathActivity a){
        ++generation;
        try{NfcAdapter ad=NfcAdapter.getDefaultAdapter(a);if(ad!=null)ad.disableReaderMode(a);}catch(RuntimeException ignored){}
        if(dialog!=null){dialog.dismiss();dialog=null;}
    }
    public static void card(String book,String phrase,String words,boolean write){
        CathActivity a=activity();if(a==null)return;
        a.runOnUiThread(()->{
            endCard(a);final long id=generation;NfcAdapter ad=NfcAdapter.getDefaultAdapter(a);
            if(ad==null||!ad.isEnabled()){message("Zapni NFC v telefonu.","Turn on NFC on your phone.","NFC am Telefon einschalten.");event("end",book,"");return;}
            dialog=new AlertDialog.Builder(a).setTitle(write?text("Záloha na NFC","Back up to NFC","NFC-Sicherung"):text("Obnova z NFC","Restore from NFC","NFC-Wiederherstellung"))
                .setMessage(write?text("Přilož prázdnou zapisovatelnou NDEF kartu.","Hold an empty writable NDEF card to the phone.","Leere beschreibbare NDEF-Karte anlegen."):
                text("Přilož kartu se zálohou CATH.","Hold the CATH backup card to the phone.","CATH-Sicherungskarte anlegen."))
                .setNegativeButton(android.R.string.cancel,(d,w)->{endCard(a);event("end",book,"");}).create();
            dialog.setOnCancelListener(d->{endCard(a);event("end",book,"");});dialog.show();
            final java.util.concurrent.atomic.AtomicBoolean claimed=new java.util.concurrent.atomic.AtomicBoolean();
            ad.enableReaderMode(a,tag->{
                if(id!=generation||!claimed.compareAndSet(false,true))return;
                io.execute(()->{
                    char[] pass=phrase.toCharArray();byte[] plain=null;
                    try{
                        Ndef n=Ndef.get(tag);if(n==null)throw new IllegalArgumentException();
                        try{
                            n.connect();
                            if(write){
                                NdefMessage old=n.getNdefMessage();
                                if(old!=null)for(NdefRecord rec:old.getRecords())if(rec.getTnf()!=NdefRecord.TNF_EMPTY)throw new IllegalStateException();
                                plain=words.getBytes(StandardCharsets.UTF_8);
                                byte[] bytes=SeedEnvelope.seal(pass,plain);
                                NdefMessage msg=new NdefMessage(NdefRecord.createMime(MIME,bytes));
                                if(!n.isWritable()||msg.toByteArray().length>n.getMaxSize())throw new IllegalArgumentException();
                                if(generation!=id)return;
                                n.writeNdefMessage(msg);
                                NdefMessage check=n.getNdefMessage();
                                if(check==null||!Arrays.equals(msg.toByteArray(),check.toByteArray()))throw new IllegalArgumentException();
                                if(generation==id)event("written",book,"");
                            }else{
                                NdefMessage msg=n.getNdefMessage();if(msg==null||msg.getRecords().length!=1)throw new IllegalArgumentException();
                                NdefRecord rec=msg.getRecords()[0];if(!MIME.equals(rec.toMimeType()))throw new IllegalArgumentException();
                                plain=SeedEnvelope.open(pass,rec.getPayload());
                                if(generation==id)event("restore",book,new String(plain,StandardCharsets.UTF_8));
                            }
                        }finally{n.close();}
                    }catch(Exception e){if(generation==id){
                        if(e instanceof IllegalStateException)message("Karta už obsahuje data. Použij prázdnou kartu.","Card contains data. Use a blank card.","Karte enthält Daten. Leere Karte verwenden.");
                        else message("Zkontroluj heslo, kapacitu a přiložení karty.","Check the passphrase, card capacity and contact.","Passphrase, Kapazität und Kontakt prüfen.");
                        event("end",book,"");}
                    }finally{
                        Arrays.fill(pass,'\0');if(plain!=null)Arrays.fill(plain,(byte)0);
                        ui.post(()->{if(generation==id)endCard(a);});
                    }
                });
            },NfcAdapter.FLAG_READER_NFC_A|NfcAdapter.FLAG_READER_NFC_B|NfcAdapter.FLAG_READER_NFC_F|NfcAdapter.FLAG_READER_NFC_V,null);
            ui.postDelayed(()->{if(generation==id){endCard(a);event("end",book,"");}},90000);
        });
    }
}

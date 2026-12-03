package eu.lajkto.cathwallet;

import android.app.AlertDialog;
import android.content.Context;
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
    public static boolean available(){
        CathActivity a=activity();if(a==null||Build.VERSION.SDK_INT<28)return false;
        if(Build.VERSION.SDK_INT>=30)return a.getSystemService(BiometricManager.class).canAuthenticate(BiometricManager.Authenticators.BIOMETRIC_STRONG)==BiometricManager.BIOMETRIC_SUCCESS;
        FingerprintManager m=a.getSystemService(FingerprintManager.class);
        return m!=null&&m.isHardwareDetected()&&m.hasEnrolledFingerprints();
    }
    public static boolean enrolled(String book){CathActivity a=activity();return a!=null&&prefs(a).contains(key(book)+".cipher");}
    public static void forget(String book){
        CathActivity a=activity();if(a==null)return;
        try{KeyStore ks=KeyStore.getInstance("AndroidKeyStore");ks.load(null);ks.deleteEntry(key(book));}catch(Exception ignored){}
        prefs(a).edit().remove(key(book)+".cipher").remove(key(book)+".iv").apply();event("settings","","");
    }
    public static void biometric(String book,String password,boolean enroll){
        CathActivity a=activity();if(a==null||!available()) {message("Silná biometrie není dostupná.","Strong biometrics unavailable.","Starke Biometrie nicht verfügbar.");return;}
        a.runOnUiThread(()->{
            if(prompt!=null)prompt.cancel();
            try{
                KeyStore ks=KeyStore.getInstance("AndroidKeyStore");ks.load(null);
                Cipher c=Cipher.getInstance("AES/GCM/NoPadding");
                if(enroll){
                    if(enrolled(book))return;
                    KeyGenParameterSpec.Builder spec=new KeyGenParameterSpec.Builder(key(book),KeyProperties.PURPOSE_ENCRYPT|KeyProperties.PURPOSE_DECRYPT)
                        .setBlockModes(KeyProperties.BLOCK_MODE_GCM).setEncryptionPaddings(KeyProperties.ENCRYPTION_PADDING_NONE)
                        .setKeySize(256).setUserAuthenticationRequired(true).setInvalidatedByBiometricEnrollment(true);
                    if(Build.VERSION.SDK_INT>=30)spec.setUserAuthenticationParameters(0,KeyProperties.AUTH_BIOMETRIC_STRONG);
                    else spec.setUserAuthenticationValidityDurationSeconds(-1);
                    KeyGenerator g=KeyGenerator.getInstance(KeyProperties.KEY_ALGORITHM_AES,"AndroidKeyStore");g.init(spec.build());c.init(Cipher.ENCRYPT_MODE,g.generateKey());
                }else{
                    c.init(Cipher.DECRYPT_MODE,ks.getKey(key(book),null),new GCMParameterSpec(128,Base64.decode(prefs(a).getString(key(book)+".iv",""),flags())));
                }
                BiometricPrompt.Builder builder=new BiometricPrompt.Builder(a).setTitle(text("Odemknutí CATH","Unlock CATH","CATH entsperren"))
                    .setNegativeButton(text("Zpět","Cancel","Abbrechen"),a.getMainExecutor(),(d,w)->{});
                if(Build.VERSION.SDK_INT>=30)builder.setAllowedAuthenticators(BiometricManager.Authenticators.BIOMETRIC_STRONG);
                final CancellationSignal current=new CancellationSignal();prompt=current;
                builder.build().authenticate(new BiometricPrompt.CryptoObject(c),current,a.getMainExecutor(),new BiometricPrompt.AuthenticationCallback(){
                    @Override public void onAuthenticationError(int code,CharSequence reason){if(prompt==current)prompt=null;event("status",book,reason.toString());}
                    @Override public void onAuthenticationSucceeded(BiometricPrompt.AuthenticationResult result){
                        if(prompt!=current || current.isCanceled())return;prompt=null;
                        byte[] bytes=null;
                        try{Cipher authenticated=result.getCryptoObject().getCipher();
                            authenticated.updateAAD(book.getBytes(StandardCharsets.UTF_8));
                            if(enroll){
                                bytes=password.getBytes(StandardCharsets.UTF_8);
                                byte[] encrypted=authenticated.doFinal(bytes);
                                prefs(a).edit().putString(key(book)+".cipher",Base64.encodeToString(encrypted,flags()))
                                    .putString(key(book)+".iv",Base64.encodeToString(authenticated.getIV(),flags())).apply();
                                event("settings",book,"");
                            }else{
                                bytes=authenticated.doFinal(Base64.decode(prefs(a).getString(key(book)+".cipher",""),flags()));
                                event("unlock",book,new String(bytes,StandardCharsets.UTF_8));
                            }
                        }catch(Exception e){failedBio();}finally{if(bytes!=null)Arrays.fill(bytes,(byte)0);}
                    }
                });
            }catch(Exception ex){failedBio();}
        });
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

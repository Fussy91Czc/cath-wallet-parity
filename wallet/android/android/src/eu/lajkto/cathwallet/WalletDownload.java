package eu.lajkto.cathwallet;
import android.app.DownloadManager;
import android.content.*;
import android.database.Cursor;
import android.net.Uri;
import android.os.ParcelFileDescriptor;
import java.io.*;
import java.util.concurrent.atomic.AtomicBoolean;
import static eu.lajkto.cathwallet.WalletExtras.*;

public final class WalletDownload {
    private static final String ID="updateDownloadId",VERSION="updateDownloadVersion",READY="updateVerified";
    private static final long LIMIT=160L*1024*1024;
    private static final AtomicBoolean copying=new AtomicBoolean();
    public static String pending(){CathActivity a=activity();return a==null?"":prefs(a).getString(VERSION,"");}
    public static String ready(){CathActivity a=activity();return a==null?"":prefs(a).getString(READY,"");}
    public static synchronized boolean begin(String version){
        CathActivity a=activity();if(a==null||!version.matches("[0-9]{1,4}(\\.[0-9]{1,4}){2}"))return false;
        if(!pending().isEmpty())return pending().equals(version);
        try {
            DownloadManager dm=a.getSystemService(DownloadManager.class);
            String name="CATH-Wallet-Android-arm64-"+version+".apk";
            long id=dm.enqueue(new DownloadManager.Request(Uri.parse("https://lajkto.eu/cath/downloads/"+name))
                .setTitle("CATH Wallet "+version).setMimeType("application/vnd.android.package-archive")
                .setNotificationVisibility(DownloadManager.Request.VISIBILITY_VISIBLE));
            if(!prefs(a).edit().putLong(ID,id).putString(VERSION,version).commit()){dm.remove(id);return false;}
            return true;
        }catch(RuntimeException e){return false;}
    }
    public static int poll(){
        CathActivity a=activity();if(a==null)return 0;
        long id=prefs(a).getLong(ID,-1);String version=pending();
        if(id<0||version.isEmpty())return 0;
        DownloadManager dm=a.getSystemService(DownloadManager.class);
        try(Cursor c=dm.query(new DownloadManager.Query().setFilterById(id))){
            if(c==null)return 1;
            if(c.moveToFirst()){
                int state=c.getInt(c.getColumnIndexOrThrow(DownloadManager.COLUMN_STATUS));
                if(state!=DownloadManager.STATUS_FAILED&&state!=DownloadManager.STATUS_SUCCESSFUL)return 1;
                if(state==DownloadManager.STATUS_SUCCESSFUL){
                    if(copying.compareAndSet(false,true))new Thread(()->finish(a,dm,id,version),"CATH-update-verify").start();
                    return 1;
                }
            }
            clear(a,id);dm.remove(id);return -1;
        }catch(RuntimeException ex){return 1;}
    }
    private static synchronized void clear(Context a,long id){if(prefs(a).getLong(ID,-1)==id)prefs(a).edit().remove(ID).remove(VERSION).commit();}
    private static void finish(CathActivity a,DownloadManager dm,long id,String version){
        File target=new File(CathUpdateProvider.path(a)),candidate=new File(target.getParentFile(),"verified-candidate.apk");
        boolean ok=false;
        try{
            long size=0;try(ParcelFileDescriptor desc=dm.openDownloadedFile(id);
                InputStream in=new ParcelFileDescriptor.AutoCloseInputStream(desc);
                FileOutputStream out=new FileOutputStream(candidate)){
                byte[] b=new byte[65536];int n;
                while((n=in.read(b))!=-1){size+=n;if(size>LIMIT)throw new IOException();out.write(b,0,n);}out.getFD().sync();
            }
            if(size>0&&CathUpdateProvider.verify(a,candidate.getPath(),version)&&candidate.renameTo(target)){
                ok=prefs(a).edit().putString(READY,version).commit();
            }
        }catch(Exception ignored){}finally{
            candidate.delete();clear(a,id);dm.remove(id);copying.set(false);
            event(ok?"updateReady":"updateFailed","",version);
        }
    }
}

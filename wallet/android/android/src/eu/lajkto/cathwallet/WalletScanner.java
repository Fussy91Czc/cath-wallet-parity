package eu.lajkto.cathwallet;

import android.app.Activity;
import android.content.Intent;
import android.hardware.Camera;
import android.os.Bundle;
import android.view.*;
import android.widget.Toast;
import com.google.zxing.*;
import com.google.zxing.common.HybridBinarizer;
import com.google.zxing.qrcode.QRCodeReader;
import java.util.List;

@SuppressWarnings("deprecation")
public final class WalletScanner extends Activity implements SurfaceHolder.Callback, Camera.PreviewCallback {
    private Camera camera;
    private SurfaceView view;
    private boolean finished;
    private final QRCodeReader reader=new QRCodeReader();
    @Override public void onCreate(Bundle state){super.onCreate(state);
        view=new SurfaceView(this);view.getHolder().addCallback(this);setContentView(view);}
    @Override public void surfaceCreated(SurfaceHolder holder){open(holder);}
    @Override public void surfaceChanged(SurfaceHolder holder,int format,int w,int h){}
    @Override public void surfaceDestroyed(SurfaceHolder holder){release();}
    @Override protected void onPause(){release();super.onPause();}
    @Override protected void onResume(){super.onResume();SurfaceView v=view;
        if(v!=null&&v.getHolder().getSurface().isValid())open(v.getHolder());}
    private void open(SurfaceHolder holder){
        if(camera!=null||finished)return;
        try{
            camera=Camera.open();Camera.Parameters p=camera.getParameters();
            List<String> modes=p.getSupportedFocusModes();
            if(modes!=null&&modes.contains(Camera.Parameters.FOCUS_MODE_CONTINUOUS_PICTURE))p.setFocusMode(Camera.Parameters.FOCUS_MODE_CONTINUOUS_PICTURE);
            Camera.Size chosen=null;
            for(Camera.Size size:p.getSupportedPreviewSizes())if(size.width<=1280&&size.height<=960&&(chosen==null||size.width>chosen.width))chosen=size;
            if(chosen!=null)p.setPreviewSize(chosen.width,chosen.height);
            camera.setParameters(p);Camera.CameraInfo info=new Camera.CameraInfo();Camera.getCameraInfo(0,info);
            camera.setDisplayOrientation((info.orientation-getWindowManager().getDefaultDisplay().getRotation()*90+360)%360);
            camera.setPreviewDisplay(holder);camera.setPreviewCallback(this);camera.startPreview();
        }catch(Exception e){release();Toast.makeText(this,WalletExtras.label(this,"Kamera není dostupná.","Camera unavailable.","Kamera nicht verfügbar."),Toast.LENGTH_LONG).show();finish();}
    }
    private void release(){if(camera!=null){camera.setPreviewCallback(null);try{camera.stopPreview();}catch(RuntimeException ignored){}camera.release();camera=null;}}
    @Override public void onPreviewFrame(byte[] data,Camera c){
        if(finished||data==null)return;
        Camera.Size s=c.getParameters().getPreviewSize();
        try{
            Result r=reader.decode(new BinaryBitmap(new HybridBinarizer(new PlanarYUVLuminanceSource(data,s.width,s.height,0,0,s.width,s.height,false))));
            String value=r.getText().trim();if(value.startsWith("cath:"))value=value.substring(5);
            if(WalletExtras.valid(value)){finished=true;setResult(RESULT_OK,new Intent().putExtra("address",value));finish();}
        }catch(ReaderException ignored){}finally{reader.reset();}
    }
}

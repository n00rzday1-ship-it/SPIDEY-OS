// SPDX-License-Identifier: GPL-3.0-or-later
package io.spidey.ride;

import android.Manifest;
import android.app.Activity;
import android.content.Intent;
import android.content.Context;
import android.content.pm.PackageManager;
import android.location.Location;
import android.location.LocationListener;
import android.location.LocationManager;
import android.net.*;
import android.os.*;
import android.view.WindowManager;
import android.webkit.*;
import android.widget.Toast;
import org.json.JSONObject;
import java.io.*;
import java.net.*;
import java.nio.charset.StandardCharsets;
import java.util.concurrent.*;
import java.util.concurrent.atomic.AtomicBoolean;

public final class MainActivity extends Activity {
    private static final int LOCATION_PERMISSION=41, SAVE_DOCUMENT=42, NOTIFY_PERMISSION=43;
    private static final int MAX_BODY=LocalLink.MAX_BODY;
    private final Handler ui=new Handler(Looper.getMainLooper());
    private final ExecutorService telemetry=Executors.newSingleThreadExecutor(),
            requests=new ThreadPoolExecutor(1,1,0L,TimeUnit.MILLISECONDS,new ArrayBlockingQueue<>(8));
    private final AtomicBoolean sending=new AtomicBoolean();
    private WebView web;
    private LocalLink link;
    private boolean visible=false;
    private String pendingFile;
    @Override public void onCreate(Bundle state){
        super.onCreate(state);
        link=new LocalLink(this);
        web=new WebView(this);
        web.setBackgroundColor(0xff0a0d13);
        WebSettings settings=web.getSettings();
        settings.setJavaScriptEnabled(true);
        settings.setDomStorageEnabled(true);
        settings.setAllowFileAccess(false);
        settings.setAllowContentAccess(false);
        settings.setAllowFileAccessFromFileURLs(false);
        settings.setAllowUniversalAccessFromFileURLs(false);
        settings.setJavaScriptCanOpenWindowsAutomatically(false);
        web.setWebViewClient(new WebViewClient(){
            @Override public boolean shouldOverrideUrlLoading(WebView view,WebResourceRequest r){return true;}
            @Override public boolean shouldOverrideUrlLoading(WebView view,String url){return true;}
        });
        web.addJavascriptInterface(new Bridge(),"SpideyAndroid");
        setContentView(web);
        web.loadUrl("file:///android_asset/index.html");
    }
    @Override protected void onStart(){super.onStart();visible=true;ui.post(tick);}
    @Override protected void onStop(){visible=false;ui.removeCallbacks(tick);super.onStop();}
    @Override protected void onDestroy(){ui.removeCallbacksAndMessages(null);requests.shutdownNow();telemetry.shutdownNow();web.removeJavascriptInterface("SpideyAndroid");web.destroy();super.onDestroy();}
    private void toast(String m){Toast.makeText(this,m,Toast.LENGTH_LONG).show();}
    private boolean allowedLocation(){return checkSelfPermission(Manifest.permission.ACCESS_FINE_LOCATION)==PackageManager.PERMISSION_GRANTED;}
    private void beginLocation(){
        if(!visible)return;
        if(!allowedLocation()){requestPermissions(new String[]{Manifest.permission.ACCESS_FINE_LOCATION,Manifest.permission.ACCESS_COARSE_LOCATION},LOCATION_PERMISSION);return;}
        if(Build.VERSION.SDK_INT>=33&&checkSelfPermission(Manifest.permission.POST_NOTIFICATIONS)!=PackageManager.PERMISSION_GRANTED){
            requestPermissions(new String[]{Manifest.permission.POST_NOTIFICATIONS},NOTIFY_PERMISSION);return;
        }
        launchRide();
    }
    private void launchRide(){
        try{
            Intent intent=new Intent(this,RideService.class);
            if(Build.VERSION.SDK_INT>=26)startForegroundService(intent);else startService(intent);
            toast("GPS forwarding started. Use Stop GPS or the ride notification to stop.");
        }catch(Exception e){toast("Could not start GPS: "+e.getMessage());}
    }
    private void stopLocation(){stopService(new Intent(this,RideService.class));}
    @Override public void onRequestPermissionsResult(int code,String[] permissions,int[] results){
        super.onRequestPermissionsResult(code,permissions,results);
        if(code==LOCATION_PERMISSION){if(allowedLocation())beginLocation();else toast("Precise location permission is required for ride GPS.");}
        if(code==NOTIFY_PERMISSION&&allowedLocation())launchRide();
    }
    private final Runnable tick=new Runnable(){
        @Override public void run(){
            if(!visible)return;
            if(!RideService.running&&sending.compareAndSet(false,true))telemetry.execute(()->{
                try{if(!RideService.running)link.call("/api/phone","POST",new JSONObject().put("gps_on",false).put("internet",link.internetAvailable()).put("provider_state","off").toString(),true);}
                catch(Exception ignored){}finally{sending.set(false);}
            });
            ui.postDelayed(this,2500);
        }
    };
    private boolean permittedPath(String path,String method){
        if("GET".equals(method))return path.matches("/api/(status|route|scan|survey|gnss|tracks\\.csv)");
        if("POST".equals(method))return path.matches("/api/(control|scan\\?kind=(wifi|ble))");
        return false;
    }
    private void respond(String id,JSONObject result){
        ui.post(()->{if(!isFinishing()&&!isDestroyed())web.evaluateJavascript("window.__nativeReply("+JSONObject.quote(id)+","+JSONObject.quote(result.toString())+")",null);});
    }
    private JSONObject error(String message){try{return new JSONObject().put("status",0).put("error",message);}catch(Exception e){return new JSONObject();}}
    public final class Bridge {
        @JavascriptInterface public boolean gpsEnabled(){return RideService.running;}
        @JavascriptInterface public void startGps(){ui.post(()->beginLocation());}
        @JavascriptInterface public void stopGps(){ui.post(()->stopLocation());}
        @JavascriptInterface public void request(String id,String path,String method,String body){
            if(id==null||!id.matches("[0-9]{1,12}")||path==null||!permittedPath(path,method)||body==null||body.length()>2048){if(id!=null)respond(id,error("Invalid request"));return;}
            try{requests.execute(()->{try{respond(id,link.call(path,method,body,false));}catch(Exception e){respond(id,error(e.getMessage()==null?"ESP32 connection failed":e.getMessage()));}});}
            catch(RejectedExecutionException e){respond(id,error("Device is busy"));}
        }
        @JavascriptInterface public void saveFile(String name,String mime,String data){
            if(name==null||!name.matches("spidey-[a-z-]+\\.(json|gpx|csv)")||mime==null||
               !(mime.equals("application/json")||mime.equals("application/gpx+xml")||mime.equals("text/csv"))||data==null||data.length()>MAX_BODY)return;
            ui.post(()->{
                if(pendingFile!=null){toast("Finish the previous export.");return;}
                pendingFile=data;
                Intent intent=new Intent(Intent.ACTION_CREATE_DOCUMENT).addCategory(Intent.CATEGORY_OPENABLE).setType(mime).putExtra(Intent.EXTRA_TITLE,name);
                try{startActivityForResult(intent,SAVE_DOCUMENT);}catch(Exception e){pendingFile=null;toast("File picker unavailable.");}
            });
        }
        @JavascriptInterface public void openExternal(String url){
            if(url==null||!(url.startsWith("https://www.openstreetmap.org/?mlat=")||url.equals("https://github.com/n00rzday1-ship-it/SPIDEY-OS")))return;
            ui.post(()->{try{startActivity(new Intent(Intent.ACTION_VIEW,Uri.parse(url)));}catch(Exception e){toast("No browser available.");}});
        }
    }
    @Override protected void onActivityResult(int code,int result,Intent data){
        super.onActivityResult(code,result,data);
        if(code!=SAVE_DOCUMENT)return;
        String content=pendingFile;pendingFile=null;
        if(result!=RESULT_OK||data==null||data.getData()==null||content==null)return;
        try(OutputStream out=getContentResolver().openOutputStream(data.getData(),"wt")){
            if(out==null)throw new IOException("Cannot open file");
            out.write(content.getBytes(StandardCharsets.UTF_8));toast("File saved.");
        }catch(Exception e){toast("Could not save file: "+e.getMessage());}
    }
}

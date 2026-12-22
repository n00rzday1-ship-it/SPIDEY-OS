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
    private static final String HOST="http://192.168.4.1";
    private static final int LOCATION_PERMISSION=41, SAVE_DOCUMENT=42;
    private static final int MAX_BODY=4*1024*1024;
    private final Handler ui=new Handler(Looper.getMainLooper());
    private final ExecutorService telemetry=Executors.newSingleThreadExecutor(),
            requests=new ThreadPoolExecutor(2,2,0L,TimeUnit.MILLISECONDS,new ArrayBlockingQueue<>(12));
    private final AtomicBoolean sending=new AtomicBoolean();
    private WebView web;
    private LocationManager locationManager;
    private ConnectivityManager connectivity;
    private volatile boolean gpsEnabled=false, visible=false;
    private volatile Location lastLocation;
    private volatile long sentAt=0;
    private String pendingFile;
    private final LocationListener listener=new LocationListener(){
        @Override public void onLocationChanged(Location l){
            if(l.hasAccuracy() && l.getAccuracy()<=100 && (lastLocation==null ||
              l.getElapsedRealtimeNanos()>lastLocation.getElapsedRealtimeNanos())) lastLocation=new Location(l);
        }
        @Override public void onProviderEnabled(String provider){}
        @Override public void onProviderDisabled(String provider){}
        @Override public void onStatusChanged(String provider,int status,Bundle extras){}
    };
    @Override public void onCreate(Bundle state){
        super.onCreate(state);
        locationManager=(LocationManager)getSystemService(LOCATION_SERVICE);
        connectivity=(ConnectivityManager)getSystemService(CONNECTIVITY_SERVICE);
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
    @Override protected void onStop(){visible=false;ui.removeCallbacks(tick);stopLocation();super.onStop();}
    @Override protected void onDestroy(){ui.removeCallbacksAndMessages(null);stopLocation();requests.shutdownNow();telemetry.shutdownNow();web.removeJavascriptInterface("SpideyAndroid");web.destroy();super.onDestroy();}
    private void toast(String m){Toast.makeText(this,m,Toast.LENGTH_LONG).show();}
    private boolean allowedLocation(){return checkSelfPermission(Manifest.permission.ACCESS_FINE_LOCATION)==PackageManager.PERMISSION_GRANTED;}
    private void beginLocation(){
        if(!visible)return;
        if(!allowedLocation()){requestPermissions(new String[]{Manifest.permission.ACCESS_FINE_LOCATION,Manifest.permission.ACCESS_COARSE_LOCATION},LOCATION_PERMISSION);return;}
        try{
            if(!locationManager.isProviderEnabled(LocationManager.GPS_PROVIDER)){
                toast("Turn on device location and try again.");return;
            }
            lastLocation=null;sentAt=0;
            locationManager.requestLocationUpdates(LocationManager.GPS_PROVIDER,1000,0,listener,Looper.getMainLooper());
            gpsEnabled=true;
            getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
            toast("GPS started. Wait outdoors for a fresh fix.");
        }catch(Exception e){stopLocation();toast("GPS unavailable: "+e.getMessage());}
    }
    private void stopLocation(){
        gpsEnabled=false;lastLocation=null;
        if(locationManager!=null)try{locationManager.removeUpdates(listener);}catch(SecurityException ignored){}
        getWindow().clearFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
    }
    @Override public void onRequestPermissionsResult(int code,String[] permissions,int[] results){
        super.onRequestPermissionsResult(code,permissions,results);
        if(code==LOCATION_PERMISSION){if(allowedLocation())beginLocation();else toast("Precise location permission is required for ride GPS.");}
    }
    private Network espNetwork() throws IOException {
        for(Network n:connectivity.getAllNetworks()){
            NetworkCapabilities cap=connectivity.getNetworkCapabilities(n);
            LinkProperties link=connectivity.getLinkProperties(n);
            if(cap==null||link==null||!cap.hasTransport(NetworkCapabilities.TRANSPORT_WIFI))continue;
            for(LinkAddress a:link.getLinkAddresses()){
                if(a.getAddress() instanceof Inet4Address && a.getAddress().getHostAddress().startsWith("192.168.4."))return n;
            }
        }
        throw new IOException("Join SPIDEY_BikeOS Wi-Fi (keep connected without internet).");
    }
    private boolean internetAvailable(){
        for(Network n:connectivity.getAllNetworks()){
            NetworkCapabilities c=connectivity.getNetworkCapabilities(n);
            if(c!=null&&c.hasCapability(NetworkCapabilities.NET_CAPABILITY_VALIDATED))return true;
        }
        return false;
    }
    private JSONObject call(String path,String method,String body) throws Exception{
        HttpURLConnection connection=(HttpURLConnection)espNetwork().openConnection(new URL(HOST+path));
        try{
            connection.setRequestMethod(method);
            connection.setConnectTimeout(3500);connection.setReadTimeout(4500);
            connection.setInstanceFollowRedirects(false);
            if("POST".equals(method)){
                byte[] bytes=body.getBytes(StandardCharsets.UTF_8);
                connection.setDoOutput(true);connection.setFixedLengthStreamingMode(bytes.length);
                connection.setRequestProperty("Content-Type","application/json");
                try(OutputStream out=connection.getOutputStream()){out.write(bytes);}
            }
            int status=connection.getResponseCode();
            InputStream input=status>=400?connection.getErrorStream():connection.getInputStream();
            String result="";
            if(input!=null)try(InputStream in=input;ByteArrayOutputStream out=new ByteArrayOutputStream()){
                byte[] buffer=new byte[4096];int read;
                while((read=in.read(buffer))!=-1){if(out.size()+read>MAX_BODY)throw new IOException("Response exceeds 4 MB");out.write(buffer,0,read);}
                result=new String(out.toByteArray(),StandardCharsets.UTF_8);
            }
            JSONObject reply=new JSONObject().put("status",status).put("body",result);
            if(status>=400){try{reply.put("error",new JSONObject(result).optString("error","HTTP "+status));}catch(Exception ignored){reply.put("error","HTTP "+status);}}
            return reply;
        }finally{connection.disconnect();}
    }
    private final Runnable tick=new Runnable(){
        @Override public void run(){
            if(!visible)return;
            if(gpsEnabled&&(!allowedLocation()||!locationManager.isProviderEnabled(LocationManager.GPS_PROVIDER)))stopLocation();
            if(sending.compareAndSet(false,true))telemetry.execute(()->{
                try{
                    boolean active=gpsEnabled&&visible;
                    call("/api/phone","POST",new JSONObject().put("gps_on",active).put("internet",internetAvailable()).toString());
                    Location fix=lastLocation;
                    if(active&&gpsEnabled&&visible&&fix!=null&&fix.getElapsedRealtimeNanos()!=sentAt &&
                       SystemClock.elapsedRealtimeNanos()-fix.getElapsedRealtimeNanos()<10_000_000_000L){
                        JSONObject data=new JSONObject().put("lat",fix.getLatitude()).put("lon",fix.getLongitude()).put("accuracy",fix.getAccuracy())
                            .put("speed",fix.hasSpeed()?fix.getSpeed():-1).put("altitude",fix.hasAltitude()?fix.getAltitude():0).put("timestamp",fix.getTime());
                        if(gpsEnabled&&visible&&call("/api/gps","POST",data.toString()).optInt("status")==200)sentAt=fix.getElapsedRealtimeNanos();
                    }
                }catch(Exception ignored){}finally{sending.set(false);}
            });
            ui.postDelayed(this,2000);
        }
    };
    private boolean permittedPath(String path,String method){
        if("GET".equals(method))return path.matches("/api/(status|route|scan|survey|tracks\\.csv)");
        if("POST".equals(method))return path.matches("/api/(control|scan\\?kind=(wifi|ble))");
        return false;
    }
    private void respond(String id,JSONObject result){
        ui.post(()->{if(!isFinishing()&&!isDestroyed())web.evaluateJavascript("window.__nativeReply("+JSONObject.quote(id)+","+JSONObject.quote(result.toString())+")",null);});
    }
    private JSONObject error(String message){try{return new JSONObject().put("status",0).put("error",message);}catch(Exception e){return new JSONObject();}}
    private final class Bridge {
        @JavascriptInterface public boolean gpsEnabled(){return gpsEnabled;}
        @JavascriptInterface public void startGps(){ui.post(()->beginLocation());}
        @JavascriptInterface public void stopGps(){ui.post(()->stopLocation());}
        @JavascriptInterface public void request(String id,String path,String method,String body){
            if(id==null||!id.matches("[0-9]{1,12}")||path==null||!permittedPath(path,method)||body==null||body.length()>2048){if(id!=null)respond(id,error("Invalid request"));return;}
            try{requests.execute(()->{try{respond(id,call(path,method,body));}catch(Exception e){respond(id,error(e.getMessage()==null?"ESP32 connection failed":e.getMessage()));}});}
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

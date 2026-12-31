// SPDX-License-Identifier: GPL-3.0-or-later
package io.spidey.ride;

import android.Manifest;
import android.app.*;
import android.content.Intent;
import android.content.pm.PackageManager;
import android.location.*;
import android.os.*;
import org.json.JSONObject;
import org.json.JSONArray;
import java.util.*;
import java.util.concurrent.*;
import java.util.concurrent.atomic.AtomicBoolean;

/** Explicit, user-started location foreground service. No background auto-start. */
public final class RideService extends Service {
    static final String STOP="io.spidey.ride.STOP_GPS";
    private static final String CHANNEL="spidey_ride";
    private static final int NOTIFICATION=22;
    static volatile boolean running=false;
    static volatile String state="off";
    static volatile long lastSuccess=0;
    private final Handler ui=new Handler(Looper.getMainLooper());
    private final ExecutorService worker=Executors.newSingleThreadExecutor();
    private final AtomicBoolean busy=new AtomicBoolean();
    private LocalLink link;
    private LocationManager manager;
    private volatile Location latest;
    private volatile long sent=-1;
    private long lastHeartbeat=0,lastSkySend=0,lastSkyStamp=-1;
    private volatile Sky sky;
    private final String session=UUID.randomUUID().toString();
    private boolean registered=false;
    private final LocationListener listener=new LocationListener(){
        @Override public void onLocationChanged(Location l){
            if(l.hasAccuracy() && l.getAccuracy()>=0 && l.getAccuracy()<=100 &&
               (latest==null||l.getElapsedRealtimeNanos()>latest.getElapsedRealtimeNanos())){
                latest=new Location(l);state="fix";
            }else if(latest==null)state="low_accuracy";
        }
        @Override public void onProviderEnabled(String provider){state="waiting";}
        @Override public void onProviderDisabled(String provider){latest=null;state="location_off";clearSky();}
        @Override public void onStatusChanged(String provider,int status,Bundle extras){}
    };
    private static final int SKY_CAP=64;
    private static final class Sat {
        int constellation,id;float az,el,cn;double mhz;boolean used;
    }
    private static final class Sky {
        final long stamp;final int total,used;final List<Sat> rows;
        Sky(long stamp,int total,int used,List<Sat> rows){this.stamp=stamp;this.total=total;this.used=used;this.rows=rows;}
    }
    private void clearSky(){sky=null;}
    private int currentSatellites(){
        Sky snapshot=sky;
        return snapshot!=null && SystemClock.elapsedRealtime()-snapshot.stamp<10000 ? snapshot.used : -1;
    }
    private final GnssStatus.Callback gnss=new GnssStatus.Callback(){
        @Override public void onStopped(){clearSky();}
        @Override public void onSatelliteStatusChanged(GnssStatus status){
            Map<Integer,Sat> unique=new HashMap<>();
            for(int i=0;i<status.getSatelliteCount();i++){
                Sat a=new Sat();
                a.constellation=status.getConstellationType(i);a.id=status.getSvid(i);
                a.az=status.getAzimuthDegrees(i);a.el=status.getElevationDegrees(i);a.cn=status.getCn0DbHz(i);
                a.mhz=status.hasCarrierFrequencyHz(i)?status.getCarrierFrequencyHz(i)/1e6:0;
                a.used=status.usedInFix(i);
                if(a.constellation<0||a.constellation>7||a.id<1||a.id>999||
                   !Float.isFinite(a.az)||a.az<0||a.az>360||!Float.isFinite(a.el)||a.el<0||a.el>90||
                   !Float.isFinite(a.cn)||a.cn<0||a.cn>100||!Double.isFinite(a.mhz)||a.mhz<0||a.mhz>10000)continue;
                int key=a.constellation*1000+a.id;Sat old=unique.get(key);
                // A multi-frequency satellite is one spacecraft ID, not multiple satellites.
                if(old!=null){boolean used=old.used||a.used;if(old.used&&!a.used||old.used==a.used&&old.cn>=a.cn)a=old;a.used=used;}
                unique.put(key,a);
            }
            List<Sat> rows=new ArrayList<>(unique.values());
            rows.sort((a,b)->{int used=Boolean.compare(b.used,a.used);if(used!=0)return used;int cn=Float.compare(b.cn,a.cn);if(cn!=0)return cn;int c=Integer.compare(a.constellation,b.constellation);return c!=0?c:Integer.compare(a.id,b.id);});
            int used=0;for(Sat a:rows)if(a.used)used++;
            int total=rows.size();
            if(rows.size()>SKY_CAP)rows=new ArrayList<>(rows.subList(0,SKY_CAP));
            sky=new Sky(SystemClock.elapsedRealtime(),total,used,rows);
        }
    };
    private void sendSky() throws Exception {
        long now=SystemClock.elapsedRealtime();Sky snapshot=sky;
        if(!running||snapshot==null||now-lastSkySend<3000||now-snapshot.stamp>=8000||snapshot.stamp<=lastSkyStamp)return;
        lastSkySend=now;
        JSONArray rows=new JSONArray();
        for(Sat a:snapshot.rows)rows.put(new JSONArray().put(a.constellation).put(a.id)
            .put(Math.round(a.az*10)/10.0).put(Math.round(a.el*10)/10.0).put(Math.round(a.cn*10)/10.0).put(a.used).put(Math.round(a.mhz*100)/100.0));
        long age=SystemClock.elapsedRealtime()-snapshot.stamp;
        if(!running||age>=8000)return;
        JSONObject info=new JSONObject().put("session",session).put("stamp",snapshot.stamp).put("age_ms",age)
            .put("total",snapshot.total).put("used",snapshot.used).put("rows",rows);
        if(link.call("/api/gnss","POST",info.toString(),true).optInt("status")==200)lastSkyStamp=snapshot.stamp;
    }
    @Override public void onCreate(){
        super.onCreate();
        manager=(LocationManager)getSystemService(LOCATION_SERVICE);
        link=new LocalLink(this);
    }
    @Override public int onStartCommand(Intent intent,int flags,int id){
        if(intent!=null&&STOP.equals(intent.getAction())){stopSelf();return START_NOT_STICKY;}
        if(running)return START_NOT_STICKY;
        if(checkSelfPermission(Manifest.permission.ACCESS_FINE_LOCATION)!=PackageManager.PERMISSION_GRANTED){stopSelf();return START_NOT_STICKY;}
        try{
            startForeground(NOTIFICATION,notification("Waiting for GPS and ESP32"));
            running=true;state="waiting";lastSuccess=0;clearSky();
            manager.requestLocationUpdates(LocationManager.GPS_PROVIDER,1000,0,listener,Looper.getMainLooper());
            if(Build.VERSION.SDK_INT>=24){registered=manager.registerGnssStatusCallback(gnss,ui);}
            ui.post(tick);
        }catch(Exception e){state="unavailable";stopSelf();}
        return START_NOT_STICKY;
    }
    private Notification notification(String message){
        NotificationManager nm=(NotificationManager)getSystemService(NOTIFICATION_SERVICE);
        Notification.Builder b;
        if(Build.VERSION.SDK_INT>=26){nm.createNotificationChannel(new NotificationChannel(CHANNEL,"SPIDEY ride GPS",NotificationManager.IMPORTANCE_LOW));b=new Notification.Builder(this,CHANNEL);}
        else b=new Notification.Builder(this);
        PendingIntent open=PendingIntent.getActivity(this,1,new Intent(this,MainActivity.class),PendingIntent.FLAG_UPDATE_CURRENT|PendingIntent.FLAG_IMMUTABLE);
        PendingIntent stop=PendingIntent.getService(this,2,new Intent(this,RideService.class).setAction(STOP),PendingIntent.FLAG_UPDATE_CURRENT|PendingIntent.FLAG_IMMUTABLE);
        return b.setSmallIcon(R.drawable.spidey_icon).setContentTitle("SPIDEY GPS forwarding").setContentText(message).setOngoing(true).setOnlyAlertOnce(true).setContentIntent(open).addAction(android.R.drawable.ic_menu_close_clear_cancel,"Stop GPS",stop).build();
    }
    private final Runnable tick=new Runnable(){
        @Override public void run(){
            if(!running)return;
            if(checkSelfPermission(Manifest.permission.ACCESS_FINE_LOCATION)!=PackageManager.PERMISSION_GRANTED){stopSelf();return;}
            if(!manager.isProviderEnabled(LocationManager.GPS_PROVIDER)){state="location_off";latest=null;clearSky();}
            Location fix=latest;
            long age=fix==null?Long.MAX_VALUE:(SystemClock.elapsedRealtimeNanos()-fix.getElapsedRealtimeNanos())/1_000_000;
            if(fix!=null&&age>8000)state="waiting";
            if(busy.compareAndSet(false,true))worker.execute(()->{
                try{
                    if(!running)return;
                    JSONObject info=new JSONObject().put("gps_on",true).put("internet",link.internetAvailable()).put("provider_state",state).put("satellites",currentSatellites());
                    Location f=latest;
                    long fixAge=f==null?Long.MAX_VALUE:(SystemClock.elapsedRealtimeNanos()-f.getElapsedRealtimeNanos())/1_000_000;
                    boolean newFix=f!=null&&fixAge>=0&&fixAge<=8000&&f.getElapsedRealtimeNanos()!=sent;
                    long now=SystemClock.elapsedRealtime();
                    if(newFix){
                        info.put("lat",f.getLatitude()).put("lon",f.getLongitude()).put("accuracy",f.getAccuracy())
                            .put("speed",f.hasSpeed()?f.getSpeed():-1).put("altitude",f.hasAltitude()?f.getAltitude():0)
                            .put("age_ms",fixAge).put("fix_elapsed_ms",f.getElapsedRealtimeNanos()/1_000_000).put("session",session);
                        if(Build.VERSION.SDK_INT>=26&&f.hasSpeedAccuracy())info.put("speed_accuracy",f.getSpeedAccuracyMetersPerSecond());
                        if(running&&link.call("/api/gps","POST",info.toString(),true).optInt("status")==200){
                            sent=f.getElapsedRealtimeNanos();lastSuccess=lastHeartbeat=now;
                        }
                    }else if(now-lastHeartbeat>=2000){
                        if(running&&link.call("/api/phone","POST",info.toString(),true).optInt("status")==200)lastSuccess=lastHeartbeat=now;
                    }
                    // Fix/heartbeat always has priority; sky uploads are rate-limited.
                    sendSky();
                }catch(Exception ignored){}finally{busy.set(false);}
            });
            int satellites=currentSatellites();
            String message=SystemClock.elapsedRealtime()-lastSuccess>6000||lastSuccess==0?"Reconnecting to ESP32":state.equals("fix")?(satellites>=0?"GPS fix · "+satellites+" satellites used":"GPS fix · sky unavailable"):state.equals("location_off")?"Enable phone location":"Waiting for a fresh GPS fix";
            ((NotificationManager)getSystemService(NOTIFICATION_SERVICE)).notify(NOTIFICATION,notification(message));
            ui.postDelayed(this,1000);
        }
    };
    @Override public void onDestroy(){
        running=false;state="off";latest=null;clearSky();
        ui.removeCallbacksAndMessages(null);
        if(manager!=null){try{manager.removeUpdates(listener);if(registered&&Build.VERSION.SDK_INT>=24)manager.unregisterGnssStatusCallback(gnss);}catch(Exception ignored){}}
        try{worker.execute(()->{try{if(!running)link.call("/api/phone","POST",new JSONObject().put("gps_on",false).put("provider_state","off").toString(),true);}catch(Exception ignored){}});}catch(RejectedExecutionException ignored){}
        worker.shutdown();stopForeground(true);
        super.onDestroy();
    }
    @Override public IBinder onBind(Intent i){return null;}
}

// SPDX-License-Identifier: GPL-3.0-or-later
package io.spidey.ride;

import android.content.Context;
import android.net.*;
import org.json.JSONObject;
import java.io.*;
import java.net.*;
import java.nio.charset.StandardCharsets;

final class LocalLink {
    private static final String HOST="http://192.168.4.1";
    static final int MAX_BODY=4*1024*1024;
    private final ConnectivityManager connectivity;
    LocalLink(Context context){connectivity=(ConnectivityManager)context.getSystemService(Context.CONNECTIVITY_SERVICE);}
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
    boolean internetAvailable(){
        for(Network n:connectivity.getAllNetworks()){
            NetworkCapabilities c=connectivity.getNetworkCapabilities(n);
            if(c!=null&&c.hasCapability(NetworkCapabilities.NET_CAPABILITY_VALIDATED))return true;
        }
        return false;
    }
    JSONObject call(String path,String method,String body,boolean fast) throws Exception{
        HttpURLConnection connection=(HttpURLConnection)espNetwork().openConnection(new URL(HOST+path));
        try{
            connection.setRequestMethod(method);
            connection.setConnectTimeout(fast?1500:3000);
            connection.setReadTimeout(fast?1800:5000);
            connection.setInstanceFollowRedirects(false);
            connection.setRequestProperty("Connection","close");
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
}

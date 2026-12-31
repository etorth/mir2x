package org.mir2x.client;

import android.content.Context;
import android.net.wifi.WifiManager;
import android.os.Build;
import android.os.Bundle;

import org.libsdl.app.SDLActivity;

public class MainActivity extends SDLActivity {
    private WifiManager.MulticastLock multicastLock;
    private boolean lanDiscover;
    private volatile String deviceName = "";

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        // set before super.onCreate(), SDL starts the native thread there
        deviceName = buildDeviceName();
        super.onCreate(savedInstanceState);
    }

    private static String buildDeviceName() {
        final String brand = Build.BRAND == null ? "" : Build.BRAND.trim();
        final String model = Build.MODEL == null ? "" : Build.MODEL.trim();

        final StringBuilder builder = new StringBuilder();
        if (!brand.isEmpty() && (model.isEmpty() || !model.toLowerCase(java.util.Locale.ROOT).startsWith(brand.toLowerCase(java.util.Locale.ROOT)))) {
            builder.append(brand);
        }
        if (!model.isEmpty()) {
            if (builder.length() > 0) {
                builder.append(' ');
            }
            builder.append(model);
        }
        return builder.toString();
    }

    public String getDeviceName() {
        return deviceName;
    }

    // called from the embedded server's native LAN discovery code, possibly on a non-UI thread
    // idempotent: holds the Wi-Fi multicast lock only while the server replies to LAN discovery
    public synchronized void setLanDiscover(boolean active) {
        if (active == lanDiscover) {
            return;
        }

        if (active) {
            if (multicastLock == null) {
                WifiManager wifiManager = (WifiManager)getApplicationContext().getSystemService(Context.WIFI_SERVICE);
                if (wifiManager == null) {
                    return;
                }
                multicastLock = wifiManager.createMulticastLock("mir2x-lan-discovery");
                multicastLock.setReferenceCounted(false);
            }
            multicastLock.acquire();
            lanDiscover = true;
        } else {
            if (multicastLock != null) {
                multicastLock.release();
            }
            lanDiscover = false;
        }
    }

    @Override
    protected void onDestroy() {
        setLanDiscover(false);
        super.onDestroy();
    }

    @Override
    protected String[] getLibraries() {
        // SDL and its satellite libraries are linked statically into libclient.so (vcpkg static triplet)
        // the default list also loads libSDL3.so, which doesn't exist here
        // SDLActivity calls SDL_main from the last library listed
        return new String[] {
            "client"
        };
    }
}

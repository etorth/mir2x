package org.mir2x.client;

import android.content.Context;
import android.net.wifi.WifiManager;

import org.libsdl.app.SDLActivity;

public class MainActivity extends SDLActivity {
    private WifiManager.MulticastLock multicastLock;
    private boolean lanDiscoveryActive;

    // called from the embedded server's native LAN discovery code, possibly on a non-UI thread
    // idempotent: holds the Wi-Fi multicast lock only while the server replies to LAN discovery
    public synchronized void setLanDiscoveryActive(boolean active) {
        if (active == lanDiscoveryActive) {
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
            lanDiscoveryActive = true;
        } else {
            if (multicastLock != null) {
                multicastLock.release();
            }
            lanDiscoveryActive = false;
        }
    }

    @Override
    protected void onDestroy() {
        setLanDiscoveryActive(false);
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

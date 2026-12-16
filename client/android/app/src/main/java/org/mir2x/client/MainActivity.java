package org.mir2x.client;

import android.content.ComponentName;
import android.content.Context;
import android.content.Intent;
import android.content.ServiceConnection;
import android.os.IBinder;
import org.libsdl.app.SDLActivity;

public class MainActivity extends SDLActivity {
    // the local server runs while it's bound, see LocalServerService
    private boolean mLocalServerBound = false;

    private final ServiceConnection mLocalServerConnection = new ServiceConnection() {
        @Override
        public void onServiceConnected(ComponentName name, IBinder service) {
        }

        @Override
        public void onServiceDisconnected(ComponentName name) {
            // the server ended, unbinds so Android doesn't restart it, choosing the local server again starts a new one
            stopLocalServer();
        }
    };

    @Override
    protected String[] getLibraries() {
        // SDL and its satellite libraries are linked statically into libclient.so (vcpkg static triplet)
        // the default list also loads libSDL3.so, which doesn't exist here
        // SDLActivity calls SDL_main from the last library listed
        return new String[] {
            "client"
        };
    }

    // called by the client through JNI, see ProcessConnectionError::startLocalServer()
    public synchronized void startLocalServer() {
        if (!mLocalServerBound) {
            mLocalServerBound = bindService(new Intent(this, LocalServerService.class), mLocalServerConnection, Context.BIND_AUTO_CREATE);
        }
    }

    private synchronized void stopLocalServer() {
        if (mLocalServerBound) {
            mLocalServerBound = false;
            unbindService(mLocalServerConnection);
        }
    }

    @Override
    protected void onDestroy() {
        // the game ends, the local server ends with it
        stopLocalServer();
        super.onDestroy();
    }
}

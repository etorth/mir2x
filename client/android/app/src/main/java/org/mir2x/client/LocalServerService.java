package org.mir2x.client;

import android.app.Service;
import android.content.Intent;
import android.content.res.AssetManager;
import android.os.Binder;
import android.os.IBinder;
import android.os.Process;
import android.util.Log;
import java.io.File;

// runs the server in its own process ":server", see android:process in AndroidManifest.xml
// MainActivity binds it for the local server, it lives as long as the game holds the binding
// the server reads its map and scripts from the APK, the database is the only file it writes
public class LocalServerService extends Service {
    private static final String TAG = "mir2x-server";

    static {
        System.loadLibrary("server");
    }

    // runs the server till it ends, returns its exit code, see server/core/src/serverjni.cpp
    private static native int nativeRun(AssetManager assets, String[] args);

    private final IBinder mBinder = new Binder();

    @Override
    public void onCreate() {
        super.onCreate();

        // the client connects to 127.0.0.1 on the server's default port, the server isn't reachable from the network
        final String[] args = {
            "--bind-address=127.0.0.1",
            "--map-path=res/map/mapbin.zsdb",
            "--script-path=server/script",
            "--db-path=" + new File(getFilesDir(), "mir2x.db3").getPath(),
        };

        final AssetManager assets = getAssets();
        new Thread(() -> {
            final int exitCode = nativeRun(assets, args);
            Log.w(TAG, "server ended with exit code " + exitCode);

            // its actor threads can't be joined, ends the process, the game sees the connection drop
            Process.killProcess(Process.myPid());
        }, "mir2x-server").start();
    }

    @Override
    public IBinder onBind(Intent intent) {
        return mBinder;
    }

    @Override
    public void onDestroy() {
        // the game released the server, ends it the same way as Ctrl+C on desktop, nothing is saved at exit
        super.onDestroy();
        Process.killProcess(Process.myPid());
    }
}

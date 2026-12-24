package org.mir2x.client;

import org.libsdl.app.SDLActivity;

public class MainActivity extends SDLActivity {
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

package dev.slendi.HexKit;

import org.libsdl.app.SDLActivity;

public class HexKitActivity extends SDLActivity {
    @Override
    public void setOrientationBis(int w, int h, boolean resizable, String hint) {
        setRequestedOrientation(android.content.pm.ActivityInfo.SCREEN_ORIENTATION_PORTRAIT);
    }

    public String fileManagerDirectory() {
        return getSharedPreferences("storage", MODE_PRIVATE)
            .getString("directory", getFilesDir().getAbsolutePath());
    }
}

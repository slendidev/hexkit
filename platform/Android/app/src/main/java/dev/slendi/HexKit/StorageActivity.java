package dev.slendi.HexKit;

import android.app.Activity;
import android.app.AlertDialog;
import android.content.Intent;
import android.net.Uri;
import android.os.Bundle;
import android.os.Environment;
import android.provider.Settings;
import android.widget.EditText;
import java.io.File;

public class StorageActivity extends Activity {
  private volatile String directory;
  private boolean prompting;
  private boolean launched;

  @Override
  public void onCreate(Bundle state) {
    super.onCreate(state);
    directory = getSharedPreferences("storage", MODE_PRIVATE).getString("directory", null);
    if (directory == null) {
      String previous =
          getSharedPreferences("HexKitActivity", MODE_PRIVATE).getString("directory", null);

      if (previous != null && new File(previous).isDirectory() && new File(previous).canWrite()) {
        directory = previous;
        getSharedPreferences("storage", MODE_PRIVATE)
            .edit()
            .putString("directory", directory)
            .apply();
      }
    }
  }

  @Override
  protected void onResume() {
    super.onResume();
    if (directory == null) chooseDirectory();
    else launchTracker();
  }

  private void chooseDirectory() {
    if (directory != null || prompting) return;

    prompting = true;

    if (android.os.Build.VERSION.SDK_INT >= 30 && !Environment.isExternalStorageManager()) {
      new AlertDialog.Builder(this)
          .setTitle("File access")
          .setMessage(
              "Allow shared storage access to browse project and sample directories, or use app"
                  + " storage.")
          .setPositiveButton(
              "Settings",
              (d, w) -> {
                prompting = false;
                startActivity(
                    new Intent(
                        Settings.ACTION_MANAGE_APP_ALL_FILES_ACCESS_PERMISSION,
                        Uri.parse("package:" + getPackageName())));
              })
          .setNegativeButton("App storage", (d, w) -> saveDirectory(getExternalFilesDir(null)))
          .setCancelable(false)
          .show();
      return;
    }

    EditText path = new EditText(this);
    path.setSingleLine(true);
    path.setText(new File(Environment.getExternalStorageDirectory(), "HexKit").getAbsolutePath());

    AlertDialog dialog =
        new AlertDialog.Builder(this)
            .setTitle("File manager directory")
            .setView(path)
            .setPositiveButton("Use directory", null)
            .setNegativeButton("App storage", (d, w) -> saveDirectory(getExternalFilesDir(null)))
            .setCancelable(false)
            .create();

    dialog.setOnShowListener(d ->
        dialog
            .getButton(AlertDialog.BUTTON_POSITIVE)
            .setOnClickListener(v -> {
              File folder = new File(path.getText().toString());
              if ((!folder.isDirectory() && !folder.mkdirs())
                  || !folder.canRead()
                  || !folder.canWrite()) {
                path.setError("Directory must be readable and writable");
                return;
              }
              saveDirectory(folder);
              dialog.dismiss();
            }));

    dialog.show();
  }

  private void saveDirectory(File folder) {
    if (folder == null) folder = getFilesDir();
    directory = folder.getAbsolutePath();
    getSharedPreferences("storage", MODE_PRIVATE).edit().putString("directory", directory).apply();
    prompting = false;
    launchTracker();
  }

  private void launchTracker() {
    if (launched || isFinishing()) return;
    launched = true;
    startActivity(new Intent(this, HexKitActivity.class));
    finish();
  }
}

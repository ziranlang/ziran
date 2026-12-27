package probe;

import android.os.Build;
import android.view.Window;
import com.ziran.app.InsetsProbe;
import com.ziran.app.ResultActivity;

/** Inspect the live window after Kotlin configures it, before finish detaches it. */
public final class Launch extends ResultActivity {
    public boolean barsVerified;
    public boolean insetsVerified;

    @Override
    @SuppressWarnings("deprecation")
    public void finish() {
        Window window = getWindow();
        barsVerified =
            edgeToEdge && statusBarColor == 0 && navigationBarColor == 0xff11182d;
        if (Build.VERSION.SDK_INT < 35) {
            barsVerified &= window.getStatusBarColor() == 0
                && window.getNavigationBarColor() == 0xff11182d;
            window.setStatusBarColor(0xff000000);
            window.setNavigationBarColor(0xff000000);
            configureSystemBars();
            barsVerified &= window.getStatusBarColor() == 0
                && window.getNavigationBarColor() == 0xff11182d;
        }
        insetsVerified = InsetsProbe.verify(window.getDecorView());
        super.finish();
    }
}

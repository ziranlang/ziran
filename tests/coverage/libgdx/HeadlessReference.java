import com.badlogic.gdx.ApplicationAdapter;
import com.badlogic.gdx.Gdx;
import com.badlogic.gdx.backends.headless.HeadlessApplication;
import com.badlogic.gdx.backends.headless.HeadlessApplicationConfiguration;
import com.badlogic.gdx.backends.headless.HeadlessFiles;
import com.badlogic.gdx.utils.GdxNativesLoader;

/**
 * Cell defaults need files. ScrollPane also captures the active application in a timer
 * task.
 */
final class HeadlessReference {
    public static void main(String[] args) {
        if (args.length == 0) {
            Gdx.files = new HeadlessFiles();
        } else {
            // Load the exact library extracted from the pinned desktop natives archive
            // once.
            System.load(args[0]);
            GdxNativesLoader.disableNativesLoading = true;
            var config = new HeadlessApplicationConfiguration();
            config.updatesPerSecond = -1;
            new HeadlessApplication(new ApplicationAdapter() {}, config);
        }
        Reference.main(new String[0]);
    }
}

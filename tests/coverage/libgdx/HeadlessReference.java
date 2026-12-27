import com.badlogic.gdx.Gdx;
import com.badlogic.gdx.backends.headless.HeadlessFiles;

/** Cell.defaults() scopes its shared constraints to the active file service. */
final class HeadlessReference {
    public static void main(String[] args) {
        Gdx.files = new HeadlessFiles();
        if (args.length == 0) {
            Reference.main(args);
        } else {
            NativeReference.main(args);
        }
    }
}

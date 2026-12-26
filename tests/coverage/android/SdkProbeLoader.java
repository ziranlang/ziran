import java.net.URL;
import java.net.URLClassLoader;
import java.nio.file.Path;

/**
 * Load the generated probe and the pinned SDK without delegating javax or XML to the
 * JDK.
 */
public final class SdkProbeLoader extends URLClassLoader {
    private final URL jar;
    private final String probe;

    private SdkProbeLoader(URL jar, URL classes, String probe) {
        super(new URL[] {jar, classes}, ClassLoader.getPlatformClassLoader());
        this.jar = jar;
        this.probe = probe;
    }

    @Override
    protected synchronized Class<?> loadClass(String name, boolean resolve)
        throws ClassNotFoundException {
        // The JVM reserves java.*. No class in that namespace is a probe target.
        if (name.startsWith("java.")) {
            return super.loadClass(name, resolve);
        }
        Class<?> type = findLoadedClass(name);
        if (type == null) {
            type = findClass(name);
            if (!name.equals(probe)
                && !jar.equals(
                    type.getProtectionDomain().getCodeSource().getLocation())) {
                throw new ClassNotFoundException(
                    "SDK class outside android.jar: " + name);
            }
        }
        if (resolve) {
            resolveClass(type);
        }
        return type;
    }

    public static void main(String[] args) throws Exception {
        URL jar = Path.of(args[0]).toUri().toURL();
        URL classes = Path.of(args[1]).toUri().toURL();
        try (SdkProbeLoader loader = new SdkProbeLoader(jar, classes, args[2])) {
            Class<?> probe = loader.loadClass(args[2]);
            probe.getMethod("main", String[].class)
                .invoke(null, (Object) new String[0]);
        }
    }
}

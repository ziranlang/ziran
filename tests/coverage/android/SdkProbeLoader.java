import java.io.InputStream;
import java.net.URL;
import java.net.URLClassLoader;
import java.nio.file.Path;
import java.util.Arrays;
import java.util.zip.ZipFile;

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
        // The JVM reserves java.*. Selected enums use verified module patches.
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

    // A parent loader can silently resolve a host JDK enum with the same name.
    // Require both a module patch and the exact bytes from the pinned jar.
    private static void verifyEnums(String[] args) throws Exception {
        try (ZipFile sdk = new ZipFile(args[0])) {
            for (int i = 3; i < args.length; i++) {
                String entry = args[i] + ".class";
                Class<?> type = Class.forName(args[i].replace('/', '.'), false,
                    ClassLoader.getPlatformClassLoader());
                URL resource = type.getResource("/" + entry);
                if (!type.isEnum() || resource == null
                    || !resource.getProtocol().equals("file")) {
                    throw new ClassNotFoundException("Unpatched SDK enum " + args[i]);
                }
                try (InputStream actual = resource.openStream();
                    InputStream expected = sdk.getInputStream(sdk.getEntry(entry))) {
                    if (!Arrays.equals(
                            actual.readAllBytes(), expected.readAllBytes())) {
                        throw new ClassNotFoundException("Wrong SDK enum " + args[i]);
                    }
                }
            }
        }
    }

    public static void main(String[] args) throws Exception {
        if (args.length > 3) {
            verifyEnums(args);
        }
        URL jar = Path.of(args[0]).toUri().toURL();
        URL classes = Path.of(args[1]).toUri().toURL();
        try (SdkProbeLoader loader = new SdkProbeLoader(jar, classes, args[2])) {
            Class<?> probe = loader.loadClass(args[2]);
            probe.getMethod("main", String[].class)
                .invoke(null, (Object) new String[0]);
        }
    }
}

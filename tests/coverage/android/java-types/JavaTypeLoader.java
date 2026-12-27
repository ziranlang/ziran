import java.io.File;
import java.io.FileInputStream;
import java.io.InputStream;
import java.net.URL;
import java.util.Arrays;
import java.util.zip.ZipFile;

/** Verify each java.* literal through the probe's own loader before executing it. */
public final class JavaTypeLoader {
    public static void main(String[] args) throws Exception {
        if (args.length < 3) {
            throw new IllegalArgumentException(
                "Expected SDK jar, probe and module/type names");
        }
        Class<?> probe =
            Class.forName(args[1], false, JavaTypeLoader.class.getClassLoader());
        try (ZipFile sdk = new ZipFile(args[0])) {
            for (int i = 2; i < args.length; i++) {
                String[] target = args[i].split("/", 2);
                String entry = target[1] + ".class";
                Class<?> type = Class.forName(
                    target[1].replace('/', '.'), false, probe.getClassLoader());
                URL resource = type.getResource("/" + entry);
                if (!target[1].startsWith("java/")
                    || !target[0].equals(type.getModule().getName()) || resource == null
                    || !resource.getProtocol().equals("file")) {
                    throw new ClassNotFoundException("Unpatched SDK type " + args[i]);
                }
                // Read the patch directly without invoking the URLConnection stub.
                try (InputStream actual =
                         new FileInputStream(new File(resource.toURI()));
                    InputStream expected = sdk.getInputStream(sdk.getEntry(entry))) {
                    if (!Arrays.equals(
                            actual.readAllBytes(), expected.readAllBytes())) {
                        throw new ClassNotFoundException("Wrong SDK type " + args[i]);
                    }
                }
            }
        }
        probe.getMethod("main", String[].class).invoke(null, (Object) new String[0]);
    }
}

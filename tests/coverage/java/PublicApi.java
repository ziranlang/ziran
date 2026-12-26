import java.lang.module.ModuleFinder;
import java.lang.reflect.*;
import java.util.*;
import java.util.stream.Collectors;

// Enumerate declarations without running class initializers. Inherited members
// belong to their declaring type. Parameter types distinguish overloads.
class PublicApi {
    static boolean visible(int flags) {
        return Modifier.isPublic(flags) || Modifier.isProtected(flags);
    }

    static String parameters(Executable method) {
        return Arrays.stream(method.getParameterTypes())
            .map(Class::getTypeName)
            .collect(Collectors.joining(",", "(", ")"));
    }

    public static void main(String[] args) throws Exception {
        if (!Runtime.version().toString().equals("21.0.13.1+2-1-deb13u1-Debian")) {
            throw new IllegalStateException("Review the JDK pin before refreshing");
        }
        boolean metadata = Arrays.equals(args, new String[] {"--metadata"});
        var rows = new TreeSet<String>();
        for (var ref : ModuleFinder.ofSystem().findAll()) {
            var descriptor = ref.descriptor();
            var module = ModuleLayer.boot().findModule(descriptor.name()).orElseThrow();
            var packages = new HashSet<String>();
            for (var export : descriptor.exports()) {
                if (!export.isQualified()) {
                    packages.add(export.source());
                }
            }
            try (var reader = ref.open()) {
                for (String file :
                    reader.list().filter(s -> s.endsWith(".class")).toList()) {
                    String name =
                        file.substring(0, file.length() - 6).replace('/', '.');
                    int separator = name.lastIndexOf('.');
                    if (separator < 0
                        || !packages.contains(name.substring(0, separator))) {
                        continue;
                    }
                    Class<?> type = Objects.requireNonNull(Class.forName(module, name));
                    if (type.isSynthetic() || type.getCanonicalName() == null) {
                        continue;
                    }
                    Class<?> parent = type;
                    while (parent != null
                        && (metadata ? Modifier.isPublic(parent.getModifiers())
                                     : visible(parent.getModifiers()))) {
                        parent = parent.getDeclaringClass();
                    }
                    if (parent != null) {
                        continue;
                    }
                    if (metadata) {
                        rows.add(name + "\t" + type.getModifiers());
                        continue;
                    }
                    String key = module.getName() + "\t" + name + "\t";
                    rows.add(key);
                    for (var field : type.getDeclaredFields()) {
                        if (visible(field.getModifiers()) && !field.isSynthetic()) {
                            rows.add(key + field.getName());
                        }
                    }
                    for (var method : type.getDeclaredMethods()) {
                        if (visible(method.getModifiers()) && !method.isSynthetic()) {
                            rows.add(key + method.getName() + parameters(method));
                        }
                    }
                    for (var ctor : type.getDeclaredConstructors()) {
                        if (visible(ctor.getModifiers()) && !ctor.isSynthetic()) {
                            rows.add(key + type.getSimpleName() + parameters(ctor));
                        }
                    }
                }
            }
        }
        rows.forEach(System.out::println);
    }
}

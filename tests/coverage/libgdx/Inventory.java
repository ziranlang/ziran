import java.lang.reflect.*;
import java.util.*;
import java.util.jar.JarFile;
import java.util.stream.Collectors;

/** Read public declarations without initializing the classes or any native backend. */
class Inventory {
    static String parameters(Executable method) {
        return Arrays.stream(method.getParameterTypes())
            .map(Class::getTypeName)
            .collect(Collectors.joining(",", "(", ")"));
    }

    static boolean visible(Member member) {
        return Modifier.isPublic(member.getModifiers()) && !member.isSynthetic();
    }

    static void item(Class<?> owner, String kind, String signature) {
        System.out.println(
            owner.getPackageName() + "\t" + kind + "\t" + owner.getName() + signature);
    }

    public static void main(String[] args) throws Exception {
        try (JarFile jar = new JarFile(args[0])) {
            for (String file :
                jar.stream().map(e -> e.getName()).sorted().toArray(String[] ::new)) {
                if (!file.endsWith(".class") || !file.startsWith("com/badlogic/gdx/"))
                    continue;
                String name = file.substring(0, file.length() - 6).replace('/', '.');
                Class<?> type =
                    Class.forName(name, false, Inventory.class.getClassLoader());
                if (!Modifier.isPublic(type.getModifiers()) || type.isSynthetic())
                    continue;
                item(type, type.isMemberClass() ? "nested" : "type", "");
                for (Field f : type.getDeclaredFields()) {
                    if (visible(f))
                        item(type, "field",
                            "#" + f.getName() + ":" + f.getType().getTypeName());
                }
                for (Constructor<?> c : type.getDeclaredConstructors()) {
                    if (visible(c))
                        item(type, "constructor", "#<init>" + parameters(c));
                }
                for (Method m : type.getDeclaredMethods()) {
                    if (visible(m) && !m.isBridge())
                        item(type, "method",
                            "#" + m.getName() + parameters(m) + ":"
                                + m.getReturnType().getTypeName());
                }
            }
        }
    }
}

import java.lang.reflect.*;
import java.util.*;
import javax.print.attribute.*;
import javax.swing.plaf.synth.Region;
import javax.swing.text.html.*;
import jdk.incubator.vector.VectorOperators;

// Read immutable backing fields, never the API observations used by the tests.
class Descriptors {
    static Object read(Object value, String key) throws Exception {
        for (Class<?> c = value.getClass(); c != null; c = c.getSuperclass()) {
            try {
                Field f = c.getDeclaredField(key);
                f.setAccessible(true);
                return f.get(value);
            } catch (NoSuchFieldException missing) {
                continue;
            }
        }
        throw new NoSuchFieldException(key);
    }
    static String accessibleText(String key, String language) throws Exception {
        String name =
            "com.sun.accessibility.internal.resources.accessibility" + language;
        ResourceBundle bundle =
            (ResourceBundle) Class.forName(name).getConstructor().newInstance();
        return bundle.containsKey(key) ? bundle.getString(key) : "";
    }
    static String data(Object v) throws Exception {
        if (v instanceof javax.accessibility.AccessibleBundle) {
            String key = (String) read(v, "key");
            return "Accessible\t" + key + "\t" + accessibleText(key, "") + "\t"
                + accessibleText(key, "_en") + "\t" + accessibleText(key, "_fr");
        }
        if (v instanceof java.awt.SystemColor)
            return "SystemColor\t" + read(v, "index");
        if (v instanceof javax.swing.text.StyleConstants)
            return "Label\t" + read(v, "representation");
        if (v instanceof java.security.spec.MGF1ParameterSpec)
            return "DigestName\t" + read(v, "mdName");
        if (v instanceof Float f)
            return "BoxFloat\t" + Double.toString(f.doubleValue());
        if (v instanceof Integer i)
            return "BoxInt\t" + i;
        if (v instanceof Boolean b)
            return "BoxBoolean\t" + b;

        if (v instanceof java.text.AttributedCharacterIterator.Attribute) {
            return "TextKey\t" + v.getClass().getName() + "\t" + read(v, "name");
        }
        if (v instanceof java.awt.AlphaComposite) {
            return "Composite\t" + read(v, "rule") + "\t" + read(v, "extraAlpha");
        }
        if (v instanceof javax.print.DocFlavor) {
            String[] parts = (String[]) read(read(v, "myMimeType"), "myPieces");
            return "Flavor\t" + read(v, "myClassName") + "\t" + parts[0] + "\t"
                + parts[1];
        }
        if (v instanceof Locale) {
            Object base = read(v, "baseLocale");
            return "Locale\t" + read(base, "language") + "\t" + read(base, "region");
        }
        if (v instanceof java.lang.constant.ClassDesc) {
            return "ClassDesc\t" + read(v, "descriptor");
        }
        if (v instanceof java.util.logging.Level) {
            return "Level\t" + read(v, "name") + "\t" + read(v, "value");
        }
        if (v instanceof java.util.jar.Attributes.Name
            || v instanceof javax.sound.sampled.Control.Type) {
            return "Label\t" + read(v, "name");
        }
        if (v instanceof java.net.SocketOption<?>) {
            return "SocketOption\t" + read(v, "name");
        }
        if (v instanceof javax.management.openmbean.SimpleType<?>) {
            return "SimpleType\t" + read(v, "className") + "\t" + read(v, "typeName")
                + "\t" + read(v, "description");
        }
        if (v instanceof javax.xml.namespace.QName) {
            return "QName\t" + read(v, "namespaceURI") + "\t" + read(v, "localPart")
                + "\t" + read(v, "prefix");
        }
        if (v instanceof java.awt.RenderingHints.Key
            || v.getClass().getName().equals("sun.awt.SunHints$Value")) {
            return "Label\t" + read(v, "description");
        }
        if (v instanceof Character.Subset)
            return "Block\t" + read(v, "name");
        if (v instanceof HTML.Tag)
            return "Tag\t" + read(v, "name") + "\t" + read(v, "blockTag") + "\t"
                + read(v, "breakTag");
        if (v instanceof HTML.Attribute)
            return "Attribute\t" + read(v, "name");
        if (v instanceof CSS.Attribute)
            return "CSS\t" + read(v, "name") + "\t" + read(v, "inherited") + "\t"
                + read(v, "defaultValue");
        if (v instanceof Region)
            return "Region\t" + read(v, "name") + "\t" + read(v, "subregion");
        if (v instanceof VectorOperators.Operator)
            return "Operator\t" + read(v, "symName") + "\t" + read(v, "opName") + "\t"
                + read(v, "opInfo");
        if (v instanceof EnumSyntax)
            return "PrintEnum\t" + read(v, "value");
        if (v instanceof Size2DSyntax)
            return "PrintSize\t" + read(v, "x") + "\t" + read(v, "y");
        if (v instanceof java.awt.Color)
            return "Color\t" + read(v, "value");
        if (v.getClass().getSuperclass() != null
            && v.getClass().getSuperclass().getName().equals(
                "java.awt.AttributeValue")) {
            int index = (int) read(v, "value");
            return "Page\t" + index + "\t" + ((String[]) read(v, "names"))[index];
        }
        return null;
    }
    public static void main(String[] args) throws Exception {
        if (!Runtime.version().toString().equals("21.0.13.1+2-1-deb13u1-Debian"))
            throw new IllegalStateException("Review JDK pin");
        var byIdentity = new IdentityHashMap<Object, String>();
        var rows = new TreeMap<String, String>();
        for (String binary : args) {
            Class<?> owner =
                Class.forName(binary, false, ClassLoader.getSystemClassLoader());
            for (Field field : owner.getDeclaredFields()) {
                int flags = field.getModifiers();
                if (!Modifier.isStatic(flags) || !Modifier.isPublic(flags)
                    || !Modifier.isFinal(flags) || field.getType().isPrimitive())
                    continue;
                Object value = field.get(null);
                if (value == null)
                    continue;
                String payload = data(value);
                if (payload == null)
                    continue;
                String key = owner.getCanonicalName() + "." + field.getName();
                byIdentity.putIfAbsent(value, key);
                rows.put(key, byIdentity.get(value) + "\t" + payload);
            }
        }
        rows.forEach((k, v) -> System.out.println(k + "\t" + v));
    }
}

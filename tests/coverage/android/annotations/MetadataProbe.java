import dalvik.annotation.TestTarget;
import dalvik.annotation.TestTargetClass;
import java.lang.annotation.ElementType;
import java.lang.annotation.Repeatable;
import java.lang.annotation.Retention;
import java.lang.annotation.RetentionPolicy;
import java.lang.annotation.Target;

@Deprecated(since = "37", forRemoval = true)
@TestTargetClass(String.class)
public class MetadataProbe {
    @TestTarget
    @Deprecated
    @interface Plain {
    }

    @TestTarget(conceptName = "search", methodName = "indexOf",
        methodArgs = {String.class, int.class})
    @Target({ElementType.TYPE, ElementType.FIELD})
    @Retention(RetentionPolicy.RUNTIME)
    @Repeatable(Markers.class)
    @interface Marker {
    }

    @Target({ElementType.TYPE, ElementType.FIELD})
    @Retention(RetentionPolicy.RUNTIME)
    @interface Markers {
        Marker[] value();
    }

    @Marker @Marker public String value;

    public static void main(String[] args) throws Exception {
        Deprecated old = MetadataProbe.class.getAnnotation(Deprecated.class);
        Deprecated plain = Plain.class.getAnnotation(Deprecated.class);
        System.out.println(old.since().equals("37") && plain.since().isEmpty());
        System.out.println(old.forRemoval() && !plain.forRemoval());
        System.out.println(Marker.class.getAnnotation(Retention.class).value()
            == RetentionPolicy.RUNTIME);
        Target target = Marker.class.getAnnotation(Target.class);
        ElementType[] types = target.value();
        boolean ordered = types.length == 2 && types[0] == ElementType.TYPE
            && types[1] == ElementType.FIELD;
        types[0] = null;
        System.out.println(ordered && target.value()[0] == ElementType.TYPE);
        System.out.println(
            Marker.class.getAnnotation(Repeatable.class).value() == Markers.class
            && MetadataProbe.class.getField("value")
                    .getAnnotationsByType(Marker.class)
                    .length
                == 2);

        TestTarget empty = Plain.class.getAnnotation(TestTarget.class);
        TestTarget search = Marker.class.getAnnotation(TestTarget.class);
        System.out.println(
            MetadataProbe.class.getAnnotation(TestTargetClass.class).value()
            == String.class);
        System.out.println(
            empty.conceptName().isEmpty() && search.conceptName().equals("search"));
        System.out.println(
            empty.methodName().isEmpty() && search.methodName().equals("indexOf"));
        Class<?>[] parameters = search.methodArgs();
        boolean signature = parameters.length == 2
            && parameters[0] == String.class && parameters[1] == int.class;
        parameters[1] = null;
        System.out.println(signature && empty.methodArgs().length == 0
            && search.methodArgs()[1] == int.class);
    }
}

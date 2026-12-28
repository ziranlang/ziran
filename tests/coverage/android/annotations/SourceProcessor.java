import android.annotation.SuppressLint;
import android.annotation.TargetApi;
import java.util.Arrays;
import java.util.Set;
import javax.annotation.processing.AbstractProcessor;
import javax.annotation.processing.Generated;
import javax.annotation.processing.RoundEnvironment;
import javax.annotation.processing.SupportedAnnotationTypes;
import javax.annotation.processing.SupportedSourceVersion;
import javax.lang.model.SourceVersion;
import javax.lang.model.element.Element;
import javax.lang.model.element.TypeElement;
import javax.lang.model.util.ElementFilter;

@SupportedAnnotationTypes("*")
@SupportedSourceVersion(SourceVersion.RELEASE_21)
public class SourceProcessor extends AbstractProcessor {
    @Override
    public boolean process(
        Set<? extends TypeElement> annotations, RoundEnvironment round) {
        if (!round.processingOver()) {
            TypeElement type =
                processingEnv.getElementUtils().getTypeElement("SourceFixture");
            Element field = ElementFilter.fieldsIn(type.getEnclosedElements()).get(0);
            check(type.getAnnotation(SuppressLint.class),
                field.getAnnotation(SuppressLint.class),
                type.getAnnotation(TargetApi.class),
                field.getAnnotation(TargetApi.class),
                type.getAnnotation(SuppressWarnings.class),
                field.getAnnotation(SuppressWarnings.class),
                type.getAnnotation(Generated.class),
                field.getAnnotation(Generated.class));
        }
        return true;
    }

    public static void check(SuppressLint lint, SuppressLint fieldLint,
        TargetApi target, TargetApi fieldTarget, SuppressWarnings warnings,
        SuppressWarnings fieldWarnings, Generated generated, Generated fieldGenerated) {
        System.out.println(
            Arrays.equals(lint.value(), new String[] {"NewApi", "WrongConstant"})
            && Arrays.equals(fieldLint.value(), new String[] {"UnusedResources"}));
        System.out.println(target.value() == 37 && fieldTarget.value() == 28);
        System.out.println(
            Arrays.equals(warnings.value(), new String[] {"deprecation", "unchecked"})
            && Arrays.equals(fieldWarnings.value(), new String[] {"rawtypes"}));
        System.out.println(
            Arrays.equals(generated.value(), new String[] {"Reader", "Writer"})
            && Arrays.equals(fieldGenerated.value(), new String[] {"Field"}));
        System.out.println(generated.date().equals("2024-01-05T12:00:00Z")
            && fieldGenerated.date().isEmpty());
        System.out.println(generated.comments().equals("sample")
            && fieldGenerated.comments().isEmpty());
    }
}

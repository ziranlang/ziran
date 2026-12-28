import android.view.ViewDebug.CapturedViewProperty;
import android.view.ViewDebug.ExportedProperty;
import android.view.ViewDebug.FlagToString;
import android.view.ViewDebug.IntToString;
import java.lang.reflect.Field;
import java.lang.reflect.Method;

public class ViewDebugProbe {
    @CapturedViewProperty @ExportedProperty public int defaults;

    @CapturedViewProperty(retrieveReturn = true)
    @ExportedProperty(category = "layout", prefix = "edge.", deepExport = true,
        resolveId = true, hasAdjacentMapping = true, formatToHexString = true,
        flagMapping =
        {
            @FlagToString(mask = 15, equals = 3, name = "low")
            , @FlagToString(mask = 240, equals = 32, name = "high", outputIf = false)
        },
        mapping =
        { @IntToString(from = -1, to = "auto")
          , @IntToString(from = 17, to = "fixed") },
        indexMapping = { @IntToString(from = 0, to = "left") })
    public int
    size() {
        return 17;
    }

    public static void main(String[] args) throws Exception {
        Field field = ViewDebugProbe.class.getField("defaults");
        Method method = ViewDebugProbe.class.getMethod("size");
        CapturedViewProperty plain = field.getAnnotation(CapturedViewProperty.class);
        CapturedViewProperty captured =
            method.getAnnotation(CapturedViewProperty.class);
        ExportedProperty base = field.getAnnotation(ExportedProperty.class);
        ExportedProperty custom = method.getAnnotation(ExportedProperty.class);
        System.out.println(!plain.retrieveReturn() && captured.retrieveReturn());
        System.out.println(
            base.category().isEmpty() && custom.category().equals("layout"));
        System.out.println(!base.deepExport() && custom.deepExport());
        System.out.println(!base.formatToHexString() && custom.formatToHexString());
        System.out.println(!base.hasAdjacentMapping() && custom.hasAdjacentMapping());
        System.out.println(base.prefix().isEmpty() && custom.prefix().equals("edge."));
        System.out.println(!base.resolveId() && custom.resolveId());

        FlagToString[] flags = custom.flagMapping();
        IntToString[] values = custom.mapping();
        IntToString[] indices = custom.indexMapping();
        System.out.println(flags[0].equals() == 3 && flags[1].equals() == 32);
        System.out.println(flags[0].mask() == 15 && flags[1].mask() == 240);
        System.out.println(
            flags[0].name().equals("low") && flags[1].name().equals("high"));
        System.out.println(flags[0].outputIf() && !flags[1].outputIf());
        System.out.println(
            values[0].from() == -1 && values[1].from() == 17 && indices[0].from() == 0);
        System.out.println(values[0].to().equals("auto")
            && values[1].to().equals("fixed") && indices[0].to().equals("left"));

        // Mutating returned arrays must leave the annotation intact.
        flags[0] = null;
        values[1] = null;
        indices[0] = null;
        System.out.println(base.flagMapping().length == 0 && flags.length == 2
            && custom.flagMapping()[0].mask() == 15);
        System.out.println(base.mapping().length == 0 && values.length == 2
            && custom.mapping()[1].from() == 17);
        System.out.println(base.indexMapping().length == 0 && indices.length == 1
            && custom.indexMapping()[0].to().equals("left"));
    }
}

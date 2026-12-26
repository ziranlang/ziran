import static android.view.View.MeasureSpec.*;
import static android.view.View.combineMeasuredStates;

import android.view.View;
import android.view.View.MeasureSpec;

public class ViewSizing {
    static void sample(int desired, int size, int mode, int state) {
        int spec = MeasureSpec.makeMeasureSpec(size, mode);
        System.out.println(spec);
        System.out.println(MeasureSpec.toString(spec));
        System.out.println(View.getDefaultSize(desired, spec));
        System.out.println(getMode(spec));
        System.out.println(android.view.View.MeasureSpec.getSize(spec));
        System.out.println(View.resolveSize(desired, spec));
        System.out.println(View.resolveSizeAndState(desired, spec, state));
        System.out.println(combineMeasuredStates(state, 0x01000100));
    }

    public static void main(String[] args) {
        sample(80, 48, AT_MOST, 0);
        sample(24, 48, AT_MOST, 0x02000008);
        sample(48, 48, AT_MOST, 0x80000000);
        sample(35, 100, EXACTLY, 0x14000100);
        sample(96, 24, UNSPECIFIED, -1);
        sample(0, 0, EXACTLY, 0);
        sample(-1, -1, -1, -1);
        sample(0x01000005, 0x40000023, 0x40000007, 0x12345678);
        int i = 3;
        System.out.println(makeMeasureSpec(i++, i++));
        System.out.println(View.resolveSizeAndState(i++, i++, i++));
        System.out.println(i);
    }
}

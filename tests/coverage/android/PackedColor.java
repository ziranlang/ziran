import static android.graphics.Color.*;
import static android.graphics.Color.alpha;

import android.graphics.Color;

// Exercise the int overloads on live arguments, including bits outside each byte.
public class PackedColor {
    static void sample(int a, int r, int g, int b) {
        int packed = Color.argb(a, r, g, b);
        System.out.println(packed);
        System.out.println(android.graphics.Color.rgb(r, g, b));
        System.out.println(alpha(packed));
        System.out.println(Color.red(packed));
        System.out.println(green(packed));
        System.out.println(Color.blue(packed));
    }

    public static void main(String[] args) {
        sample(0, 0, 0, 0);
        sample(255, 255, 255, 255);
        sample(128, 1, 254, 127);
        sample(127, 204, 17, 85);
        sample(256, 256, 512, 1024);
        sample(0, -2, 3, 4);
        sample(1, 2, -3, 4);
        sample(1, 2, 3, -4);
        int i = 16;
        System.out.println(Color.argb(i++, i++, i++, i++));
        System.out.println(Color.rgb(i + 1, i - 2, i ^ 255));
        System.out.println(Color.alpha(Color.argb(231, 5, 6, 7)));
    }
}

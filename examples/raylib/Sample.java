import org.ziran.Raylib;

public class Sample {
    public static double sample(int step) {
        return Raylib.ColorLerpRGBA(0x153967ff, 0x64efbaff, step / 8.0);
    }
}

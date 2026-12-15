import org.ziran.Raygui;

public class Sample {
    public static double sample(int step) {
        Raygui.GuiSetStyle(0, 1, 0x315987ff);
        Raygui.GuiSetStyle(2, 4, 0x126e73ff);
        Raygui.GuiSetStyle(2, 7, 0x633aa6ff);
        Raygui.GuiSetStyle(2, 10, 0x626c7aff);
        Raygui.GuiSetState(step);
        return Raygui.GuiGetStyle(2, 1 + 3 * Raygui.GuiGetState());
    }
}

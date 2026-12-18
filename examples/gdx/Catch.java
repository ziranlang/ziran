package examples.gdx;

import com.badlogic.gdx.math.Rectangle;
import com.badlogic.gdx.math.Vector2;
import ziran.Values;

public class Catch {
    public Object player = Rectangle(124, 56, 72, 20);
    public Object drop = Vector2(160, 348);
    public Object velocity = Vector2(0, -4);
    public int score;
    public int missed;
    private int seed = 17;

    public boolean step() {
        Values.method(drop, "add", velocity);
        return (boolean) Values.method(player, "contains", drop);
    }

    public void move(float x) {
        Values.set(player, "x", Math.max(0, Math.min(248, x - 36)));
    }

    public void tick() {
        if (missed >= 3)
            return;
        boolean caught = step();
        if (caught || (double) Values.get(drop, "y") < 0) {
            if (caught)
                score = score + 1;
            else
                missed = missed + 1;
            seed = (seed * 73 + 41) % 277;
            Values.method(drop, "set", seed + 22, 348);
            Values.set(velocity, "y", -4 - Math.min(4, score * 0.25f));
        }
    }

    public static void main(String[] args) {
        Catch game = new Catch();
        Values.method(game.player, "set", 0, 0, 32, 8);
        Values.method(game.drop, "set", 16, 24);
        int ticks = 1;
        while (!game.step()) {
            ticks = ticks + 1;
        }
        System.out.println(ticks);
    }
}

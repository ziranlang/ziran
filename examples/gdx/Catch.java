package examples.gdx;

import com.badlogic.gdx.math.Rectangle;
import com.badlogic.gdx.math.Vector2;

public class Catch {
    public Rectangle player = new Rectangle(0, 0, 32, 8);
    public Vector2 drop = new Vector2(16, 24);
    public Vector2 velocity = new Vector2(0, -4);

    public boolean step() {
        drop.add(velocity);
        return player.contains(drop);
    }

    public static void main(String[] args) {
        Catch game = new Catch();
        int ticks = 1;
        while (!game.step()) {
            ticks = ticks + 1;
        }
        System.out.println(ticks);
    }
}

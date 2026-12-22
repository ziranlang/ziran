package examples.gdx;

import com.badlogic.gdx.math.Rectangle;
import com.badlogic.gdx.math.Vector2;

public class Catch {
    public Rectangle player = new Rectangle(124, 56, 72, 20);
    public Vector2 drop = new Vector2(160, 348);
    public Vector2 velocity = new Vector2(0, -4);
    public int score;
    public int missed;
    private int seed = 17;

    public boolean step() {
        drop.add(velocity);
        return player.contains(drop);
    }

    public void move(float x) {
        player.x = Math.max(0, Math.min(248, x - 36));
    }

    public void tick() {
        if (missed >= 3)
            return;
        boolean caught = step();
        if (caught || drop.y < 0) {
            if (caught)
                score = score + 1;
            else
                missed = missed + 1;
            seed = (seed * 73 + 41) % 277;
            drop.set(seed + 22, 348);
            velocity.y = -4 - Math.min(4, score * 0.25f);
        }
    }

    public static void main(String[] args) {
        Catch game = new Catch();
        game.player.set(0, 0, 32, 8);
        game.drop.set(16, 24);
        int ticks = 1;
        while (!game.step()) {
            ticks = ticks + 1;
        }
        System.out.println(ticks);
    }
}

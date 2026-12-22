import examples.Values;
import love.event;
import love.filesystem;
import love.graphics;
import love.math;
import love.open;
import love.run;
import love.window;

interface KeyPressed {
    void call(String key, String scancode, boolean isrepeat);
}

interface Draw {
    void call();
}

interface Update {
    void call(double dt);
}

public class Game {
    static int frames = 0;

    static void keypressed(String key, String scancode, boolean isrepeat) {
        System.out.println("key " + key + " " + isrepeat);
    }

    static void update(double dt) {
        frames++;
        if (frames == 2) {
            window.setTitle("Game");
            System.out.println("title " + window.getTitle());
            filesystem.setIdentity("ziran-love-languages");
            filesystem.write("note.txt", "saved");
            System.out.println("file " + filesystem.read("note.txt")[0]);
            math.setRandomSeed(7);
            double roll = math.random(6);
            System.out.println("random " + (roll >= 1 && roll <= 6));
            event.push("keypressed", "b", "b", false);
        }
        if (frames == 5) {
            event.quit();
        }
    }

    static void draw() {
        if (frames != 2) {
            return;
        }
        var canvas = graphics.newCanvas(32, 32);
        graphics.setCanvas(canvas);
        graphics.setColor(1, 0, 0);
        graphics.polygon("fill", new double[] {0, 0, 32, 0, 32, 32, 0, 32});
        graphics.setColor(0, 0, 1);
        graphics.ellipse("fill", 16, 16, 8, 8);
        graphics.setCanvas();
        var pixels = canvas.newImageData();
        var corner = pixels.getPixel(2, 2);
        System.out.println("corner " + corner[0] + " " + corner[2]);
        var middle = pixels.getPixel(16, 16);
        System.out.println("middle " + middle[0] + " " + middle[2]);
    }

    public static void main(String[] args) {
        var love = open();
        KeyPressed pressed = (key, scancode, isrepeat) -> keypressed(key, scancode, isrepeat);
        Update updated = dt -> update(dt);
        Values.set(love, "keypressed", Values.get(pressed, "call"));
        Draw drawn = () -> draw();
        Values.set(love, "draw", Values.get(drawn, "call"));
        Values.set(love, "update", Values.get(updated, "call"));
        run();
    }
}

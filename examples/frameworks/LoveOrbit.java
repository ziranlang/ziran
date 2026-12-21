import examples.Love;

public class LoveOrbit {
    private double angle = 0;
    private double speed = 1;

    public void load() {
        Love.window.setMode(720, 360);
        Love.graphics.setBackgroundColor(0.05, 0.08, 0.18);
    }

    public void mousepressed() {
        speed = -speed;
    }

    public void update(double dt) {
        angle += dt * speed;
    }

    public void draw() {
        var graphics = Love.graphics;
        graphics.setColor(1, 0.75, 0.26);
        graphics.circle("fill", 360, 180, 32);
        for (int i = 1; i <= 3; i++) {
            double radius = 30 + i * 40;
            double phase = angle * 2 / i + i * 2;
            graphics.setColor(0.2, 0.31, 0.47);
            graphics.circle("line", 360, 180, radius);
            graphics.setColor(0.2 * i, 0.95, 1);
            graphics.circle("fill", 360 + radius * Math.cos(phase),
                180 + radius * Math.sin(phase), 5 + i * 3);
        }
    }

    public static void main(String[] args) {
        Love.launch(new LoveOrbit());
    }
}

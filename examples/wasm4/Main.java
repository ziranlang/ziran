import examples.Cartridge;

public class Main {
    public static void main(String[] args) {
        Cartridge.play("orbit", Cartridge.update, Cartridge.start);
    }
}

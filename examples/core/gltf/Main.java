import ziran.Gltf;
import ziran.Values;

public class Main {
    public static void main(String[] args) {
        var json = "{\"asset\":{\"version\":\"2.0\"},\"nodes\":[{\"name\":\"Root\"}]}";
        var model = Gltf.inspect(Gltf.encodeUtf8(json));
        System.out.println(Values.get(model, "nodes"));
    }
}

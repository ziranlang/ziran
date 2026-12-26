import com.badlogic.gdx.math.Vector2;

class JavaVectorArrays {
    public static void main(String[] args) {
        Vector2[] points = new Vector2[2];
        points[0] = new Vector2(-2, 11);
        System.out.println((int) points[0].x);
        System.out.println(points[1] == null);

        Vector2[] initialized = new Vector2[] {new Vector2(-2, 11), null};
        System.out.println((int) initialized[0].y);
        System.out.println(initialized[1] == null);
        Vector2[] leading = {null, initialized[0]};
        System.out.println(leading[0] == null);
        System.out.println(leading[1] == initialized[0]);

        points[1] = points[0].cpy();
        System.out.println(points[1] instanceof Vector2);

        Object[] alias = points;
        try {
            alias[0] = "wrong type";
        } catch (ArrayStoreException expected) {
            System.out.println(alias[0] == points[0]);
        }
        System.out.println((int) points[0].y);
    }
}

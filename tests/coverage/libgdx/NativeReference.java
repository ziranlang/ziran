/** Load only the pinned desktop JNI library for the JVM's strided Matrix4 calls. */
final class NativeReference {
    public static void main(String[] args) {
        System.load(args[0]);
        Reference.main(new String[0]);
    }
}

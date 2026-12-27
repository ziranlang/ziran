package android.nfc;

public final class Tag {
    private final byte[] id;

    public Tag(byte[] id) {
        this.id = id;
    }

    public byte[] getId() {
        return id;
    }
}

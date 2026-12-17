import ziran.Links;
import ziran.Values;

public class Main {
    public static void main(String[] args) {
        System.out.println(Links.validLinkName("notes.v1"));
        var edit = Values.record("base", "r1", "id", "edit", "session_id", "row",
            "deleted", false, "rounds", Values.array(7));
        System.out.println(Links.encodeLinkEdit(edit));
    }
}

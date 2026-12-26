import ziran.Unicode;
import ziran.Values;

public class Main {
    public static void main(String[] args) {
        System.out.println(Unicode.transform("Straße", 4));
        System.out.println(Unicode.transform("Å", 1));
        System.out.println(Values.get(Unicode.boundaries("ÅB", 0), 1));
        System.out.println(Values.get(Unicode.visualOrder("אב", -1), 0));
    }
}

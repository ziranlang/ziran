import ziran.Workbook;

public class Main {
    public static void main(String[] args) {
        var book = Workbook.createWorkbook();
        book.setCell(0, 0, 0, "41");
        book.setCell(0, 0, 1, "=A1+1");
        book.evaluate();
        System.out.println(book.cellValue(0, 0, 1));
        System.out.println(book.cellDisplay(0, 0, 1));
        System.out.println(book.csvText(0));
        book.free();
    }
}

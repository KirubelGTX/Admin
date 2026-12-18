public class BootArtTarget {
    public static void main(String[] args) throws Exception {
        while (true) {
            if (Runtime.getRuntime() == null) break;
            System.out.println("isDigit('X'): " + Character.isDigit('X'));
            System.out.println("isLetter('5'): " + Character.isLetter('5'));
            System.out.println("isWhitespace('X'): " + Character.isWhitespace('X'));
            System.out.println("---");
            Thread.sleep(2000);
        }
    }
}
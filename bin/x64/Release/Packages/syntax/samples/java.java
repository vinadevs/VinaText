package demo;

import java.util.List;

/** Javadoc comment */
public class Main {
    @Override
    public String toString() { return "Main"; }
    public static void main(String[] args) {
        List<Integer> values = List.of(1, 2, 3); // line comment
        int sum = values.stream().mapToInt(Integer::intValue).sum();
    }
}

public class CompilerTest {
    public static void main(String[] args) throws Exception {
        String source = String.join("\n",
            "let left = 20",
            "color accent = #123456",
            "background slate",
            "window x=$left y=10 width=200 height=100 color=gray frame=accent title=\"TOOLS\"",
            "text x=30 y=40 value=\"Hello 42\" color=white size=2",
            "button id=save x=30 y=60 width=80 height=24 color=accent text=\"Save\" on_click=save_action",
            "progress_bar x=30 y=90 width=100 height=8 value=1 max=2 color=green",
            "circle x=40 y=40 radius=5 color=yellow",
            "if true {",
            "for i in 0..3 {",
            "pixel x=$i y=120 color=accent",
            "}",
            "} else {",
            "line x1=0 y1=0 x2=10 y2=10 color=white",
            "}"
        );
        String output = Compiler.compile(source);
        contains(output, "draw_text(30, 40, \"Hello 42\"");
        contains(output, "draw_circle(40, 40, 5");
        contains(output, "draw_rect(30, 90, 50, 8");
        contains(output, "0x00123456");
        contains(output, "for (int __oslang_loop_0 = 0; __oslang_loop_0 < 3;");
        contains(output, "draw_pixel(__oslang_loop_0, 120");
        contains(output, "extern void save_action(void);");
        contains(output, "oslang_get_buttons(int *count)");
        contains(output, "{\"save\", 30, 60, 80, 24, save_action}");

        String legacy = Compiler.compile("background slate\ntaskbar black\nbutton x=1 y=2 width=3 height=4 color=blue");
        contains(legacy, "draw_rect(0, screen_height - 40, screen_width, 40");

        expectError("unknown_command", 1, "Unknown command");
        expectError("pixel x=1 y=$missing color=white", 1, "Unknown variable");
        expectError("button id=go x=1 y=1 width=5 height=5 color=blue on_click=bad-name", 1,
            "C-compatible function name");
        expectError("panel x=1 y=1 width=5 height=5 color=blue title=ignored", 1,
            "Unknown parameter `title`");
        System.out.println("Compiler tests passed");
    }

    private static void contains(String text, String expected) {
        if (!text.contains(expected)) {
            throw new AssertionError("Expected generated C to contain: " + expected);
        }
    }

    private static void expectError(String source, int line, String message) throws Exception {
        try {
            Compiler.compile(source);
        } catch (Compiler.CompileException e) {
            if (e.getLine() != line || !e.getMessage().contains(message)) {
                throw new AssertionError("Unexpected compiler error: " + e.getLine() + ": " + e.getMessage());
            }
            return;
        }
        throw new AssertionError("Expected compile error containing: " + message);
    }
}

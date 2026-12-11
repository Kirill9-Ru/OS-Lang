import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Path;
import java.nio.file.Paths;
import java.util.ArrayDeque;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.Deque;
import java.util.HashMap;
import java.util.HashSet;
import java.util.LinkedHashMap;
import java.util.LinkedHashSet;
import java.util.List;
import java.util.Map;
import java.util.Set;
import java.util.regex.Matcher;
import java.util.regex.Pattern;

public class Compiler {
    private static final Pattern IDENTIFIER = Pattern.compile("[A-Za-z_][A-Za-z0-9_]*");
    private static final Pattern DECLARATION = Pattern.compile(
        "^(let|color)\\s+([A-Za-z_][A-Za-z0-9_]*)\\s*=\\s*(.+)$"
    );
    private static final Pattern LOOP = Pattern.compile(
        "^for\\s+([A-Za-z_][A-Za-z0-9_]*)\\s+in\\s+(-?\\d+)\\.\\.(-?\\d+)\\s*\\{$"
    );
    private static final Pattern VARIABLE_REFERENCE = Pattern.compile("\\$([A-Za-z_][A-Za-z0-9_]*)");
    private static final Map<String, Integer> COLORS = colors();
    private static final int[][] FONT = {
        {14, 17, 17, 31, 17, 17, 17}, {30, 17, 17, 30, 17, 17, 30},
        {14, 17, 16, 16, 16, 17, 14}, {30, 17, 17, 17, 17, 17, 30},
        {31, 16, 16, 30, 16, 16, 31}, {31, 16, 16, 30, 16, 16, 16},
        {14, 17, 16, 23, 17, 17, 15}, {17, 17, 17, 31, 17, 17, 17},
        {14, 4, 4, 4, 4, 4, 14}, {7, 2, 2, 2, 18, 18, 12},
        {17, 18, 20, 24, 20, 18, 17}, {16, 16, 16, 16, 16, 16, 31},
        {17, 27, 21, 21, 17, 17, 17}, {17, 25, 21, 19, 17, 17, 17},
        {14, 17, 17, 17, 17, 17, 14}, {30, 17, 17, 30, 16, 16, 16},
        {14, 17, 17, 17, 21, 18, 13}, {30, 17, 17, 30, 20, 18, 17},
        {15, 16, 16, 14, 1, 1, 30}, {31, 4, 4, 4, 4, 4, 4},
        {17, 17, 17, 17, 17, 17, 14}, {17, 17, 17, 17, 17, 10, 4},
        {17, 17, 17, 21, 21, 21, 10}, {17, 17, 10, 4, 10, 17, 17},
        {17, 17, 10, 4, 4, 4, 4}, {31, 1, 2, 4, 8, 16, 31},
        {14, 17, 19, 21, 25, 17, 14}, {4, 12, 4, 4, 4, 4, 14},
        {14, 17, 1, 2, 4, 8, 31}, {30, 1, 1, 14, 1, 1, 30},
        {2, 6, 10, 18, 31, 2, 2}, {31, 16, 16, 30, 1, 1, 30},
        {14, 16, 16, 30, 17, 17, 14}, {31, 1, 2, 4, 8, 8, 8},
        {14, 17, 17, 14, 17, 17, 14}, {14, 17, 17, 15, 1, 1, 14},
        {14, 17, 1, 2, 4, 0, 4}
    };

    public static final class CompileException extends Exception {
        private final int line;

        CompileException(int line, String message) {
            super(message);
            this.line = line;
        }

        public int getLine() {
            return line;
        }
    }

    public static String compile(String source) throws CompileException {
        return new Parser(source).compile();
    }

    public static void main(String[] args) {
        if (args.length < 1 || args.length > 2) {
            System.err.println("Usage: java Compiler <file.os.lang> [output.c]");
            System.exit(2);
        }

        Path input = Paths.get(args[0]);
        Path output = args.length == 2 ? Paths.get(args[1]) : Paths.get("translated_kernel.c");
        try {
            String source = new String(Files.readAllBytes(input), StandardCharsets.UTF_8);
            Files.write(output, compile(source).getBytes(StandardCharsets.UTF_8));
            System.out.println("[OS-Lang v2.0]: " + input + " compiled to " + output);
        } catch (CompileException e) {
            System.err.println(input + ":" + e.getLine() + ": error: " + e.getMessage());
            System.exit(1);
        } catch (IOException e) {
            System.err.println("[Error]: " + e.getMessage());
            System.exit(1);
        }
    }

    private static Map<String, Integer> colors() {
        Map<String, Integer> result = new LinkedHashMap<>();
        result.put("black", 0x000000);
        result.put("white", 0xFFFFFF);
        result.put("blue", 0x0078D4);
        result.put("slate", 0x1E1E1E);
        result.put("gray", 0x2D2D2D);
        result.put("orange", 0xFF8800);
        result.put("red", 0xD32F2F);
        result.put("green", 0x4CAF50);
        result.put("yellow", 0xFFEB3B);
        result.put("transparent", 0x000000);
        return result;
    }

    private static final class Block {
        final String type;
        final String variable;
        final String previousVariable;
        boolean hasElse;

        Block(String type, String variable, String previousVariable) {
            this.type = type;
            this.variable = variable;
            this.previousVariable = previousVariable;
        }
    }

    private static final class Button {
        final String id;
        final int x;
        final int y;
        final int width;
        final int height;
        final String callback;

        Button(String id, int x, int y, int width, int height, String callback) {
            this.id = id;
            this.x = x;
            this.y = y;
            this.width = width;
            this.height = height;
            this.callback = callback;
        }
    }

    private static final class Parser {
        private final String[] lines;
        private final StringBuilder body = new StringBuilder();
        private final Map<String, String> constants = new HashMap<>();
        private final Map<String, String> loopVariables = new HashMap<>();
        private final Deque<Block> blocks = new ArrayDeque<>();
        private final List<Button> buttons = new ArrayList<>();
        private final Set<String> buttonIds = new HashSet<>();
        private final Set<String> callbacks = new LinkedHashSet<>();
        private int loopCounter;

        Parser(String source) {
            lines = source.split("\\R", -1);
        }

        String compile() throws CompileException {
            for (int i = 0; i < lines.length; i++) {
                compileLine(lines[i], i + 1);
            }
            if (!blocks.isEmpty()) {
                throw error(lines.length, "Unclosed " + blocks.peek().type + " block");
            }
            return prelude() + "\nvoid main() __asm__(\"_main\");\n\n"
                + "void _main(void) {\n" + body + "    while (1) { __asm__(\"hlt\"); }\n}\n\n"
                + buttonApi();
        }

        private void compileLine(String original, int lineNumber) throws CompileException {
            String line = stripComment(original).trim();
            if (line.isEmpty()) return;

            Matcher declaration = DECLARATION.matcher(line);
            if (declaration.matches()) {
                declare(declaration.group(1), declaration.group(2), declaration.group(3).trim(), lineNumber);
                return;
            }

            if (line.startsWith("for ")) {
                openLoop(line, lineNumber);
                return;
            }
            if (line.startsWith("if ")) {
                openIf(line, lineNumber);
                return;
            }
            if (line.equals("} else {")) {
                openElse(lineNumber);
                return;
            }
            if (line.equals("}")) {
                closeBlock(lineNumber);
                return;
            }

            List<String> tokens = tokenize(line, lineNumber);
            String command = tokens.get(0).toLowerCase();
            Map<String, String> args;
            switch (command) {
                case "background":
                case "taskbar":
                    String backgroundValue;
                    if (tokens.size() == 2 && !tokens.get(1).contains("=")) {
                        backgroundValue = tokens.get(1);
                    } else {
                        args = parseArgs(tokens, 1, lineNumber);
                        ensureOnly(args, lineNumber, "color");
                        backgroundValue = required(args, "color", lineNumber);
                    }
                    int backgroundColor = color(command.equals("taskbar") && backgroundValue.equals("black")
                        ? "#101010" : backgroundValue, lineNumber);
                    if (command.equals("background")) {
                        emit("draw_rect(0, 0, screen_width, screen_height, " + cColor(backgroundColor) + ");");
                    } else {
                        emit("draw_rect(0, screen_height - 40, screen_width, 40, " + cColor(backgroundColor) + ");");
                    }
                    return;
                case "start_button":
                    if (tokens.size() != 1) throw error(lineNumber, "`start_button` takes no parameters");
                    emit("draw_deltakill_logo(20, screen_height - 36);");
                    return;
                case "let":
                case "color":
                    throw error(lineNumber, "Use `" + command + " name = value`");
                case "pixel":
                    args = parseArgs(tokens, 1, lineNumber);
                    ensureOnly(args, lineNumber, "x", "y", "color");
                    emit("draw_pixel(" + integerExpression(required(args, "x", lineNumber), lineNumber) + ", "
                        + integerExpression(required(args, "y", lineNumber), lineNumber) + ", "
                        + cColor(color(required(args, "color", lineNumber), lineNumber)) + ");");
                    return;
                case "line":
                    args = parseArgs(tokens, 1, lineNumber);
                    ensureOnly(args, lineNumber, "x1", "y1", "x2", "y2", "color");
                    emit("draw_line(" + integerExpression(required(args, "x1", lineNumber), lineNumber) + ", "
                        + integerExpression(required(args, "y1", lineNumber), lineNumber) + ", "
                        + integerExpression(required(args, "x2", lineNumber), lineNumber) + ", "
                        + integerExpression(required(args, "y2", lineNumber), lineNumber) + ", "
                        + cColor(color(required(args, "color", lineNumber), lineNumber)) + ");");
                    return;
                case "circle":
                    args = parseArgs(tokens, 1, lineNumber);
                    ensureOnly(args, lineNumber, "x", "y", "radius", "color");
                    int radius = integer(required(args, "radius", lineNumber), lineNumber);
                    if (radius < 0) throw error(lineNumber, "Circle radius cannot be negative");
                    emit("draw_circle(" + integerExpression(required(args, "x", lineNumber), lineNumber) + ", "
                        + integerExpression(required(args, "y", lineNumber), lineNumber) + ", " + radius + ", "
                        + cColor(color(required(args, "color", lineNumber), lineNumber)) + ");");
                    return;
                case "panel":
                case "window":
                    compilePanel(command, tokens, lineNumber);
                    return;
                case "button":
                    compileButton(tokens, lineNumber);
                    return;
                case "progress_bar":
                    compileProgressBar(tokens, lineNumber);
                    return;
                case "text":
                    compileText(tokens, lineNumber);
                    return;
                default:
                    throw error(lineNumber, "Unknown command `" + tokens.get(0) + "`");
            }
        }

        private void declare(String kind, String name, String rawValue, int line) throws CompileException {
            if (constants.containsKey(name) || loopVariables.containsKey(name)) {
                throw error(line, "Variable `" + name + "` is already declared");
            }
            String value;
            if (kind.equals("color")) {
                value = String.format("#%06X", color(rawValue, line));
            } else if (rawValue.equals("true")) {
                value = "1";
            } else if (rawValue.equals("false")) {
                value = "0";
            } else if (rawValue.matches("-?\\d+")) {
                value = rawValue;
            } else {
                try {
                    value = String.format("#%06X", color(rawValue, line));
                } catch (CompileException e) {
                    throw error(line, "Expected an integer or color value for `" + name + "`");
                }
            }
            constants.put(name, value);
        }

        private void openLoop(String line, int lineNumber) throws CompileException {
            Matcher matcher = LOOP.matcher(line);
            if (!matcher.matches()) {
                throw error(lineNumber, "Expected `for name in start..end {` (end is exclusive)");
            }
            String name = matcher.group(1);
            if (constants.containsKey(name)) throw error(lineNumber, "Loop variable shadows `" + name + "`");
            int start = parseInt(matcher.group(2), lineNumber);
            int end = parseInt(matcher.group(3), lineNumber);
            String generated = "__oslang_loop_" + loopCounter++;
            emit("for (int " + generated + " = " + start + "; " + generated + " < " + end
                + "; ++" + generated + ") {");
            String previous = loopVariables.put(name, generated);
            blocks.push(new Block("for", name, previous));
        }

        private void openIf(String line, int lineNumber) throws CompileException {
            if (!line.endsWith("{")) throw error(lineNumber, "Expected `{` after if condition");
            String condition = line.substring(3, line.length() - 1).trim();
            if (condition.isEmpty()) throw error(lineNumber, "If condition cannot be empty");
            condition = VARIABLE_REFERENCE.matcher(condition).replaceAll(match -> {
                String name = match.group(1);
                String loop = loopVariables.get(name);
                String value = loop != null ? loop : constants.get(name);
                return value == null ? "$" + name : Matcher.quoteReplacement(value);
            });
            if (condition.contains("$")) {
                Matcher ref = VARIABLE_REFERENCE.matcher(condition);
                if (ref.find()) throw error(lineNumber, "Unknown variable `" + ref.group(1) + "`");
            }
            condition = condition.replaceAll("\\btrue\\b", "1").replaceAll("\\bfalse\\b", "0");
            if (!condition.matches("[A-Za-z0-9_\\s()+*/%<>=!&|.-]+")) {
                throw error(lineNumber, "Invalid characters in if condition");
            }
            emit("if (" + condition + ") {");
            blocks.push(new Block("if", null, null));
        }

        private void openElse(int lineNumber) throws CompileException {
            if (blocks.isEmpty() || !blocks.peek().type.equals("if")) {
                throw error(lineNumber, "`} else {` must follow an if block");
            }
            if (blocks.peek().hasElse) throw error(lineNumber, "An if block can only have one else");
            blocks.peek().hasElse = true;
            emitAt("} else {", blocks.size() - 1);
        }

        private void closeBlock(int lineNumber) throws CompileException {
            if (blocks.isEmpty()) throw error(lineNumber, "Unexpected `}`");
            Block block = blocks.pop();
            emit("}");
            if (block.type.equals("for")) {
                if (block.previousVariable == null) loopVariables.remove(block.variable);
                else loopVariables.put(block.variable, block.previousVariable);
            }
        }

        private void compilePanel(String command, List<String> tokens, int lineNumber) throws CompileException {
            Map<String, String> args = parseArgs(tokens, 1, lineNumber);
            if (command.equals("window")) {
                ensureOnly(args, lineNumber, "x", "y", "width", "height", "color", "frame", "title");
            } else {
                ensureOnly(args, lineNumber, "x", "y", "width", "height", "color");
            }
            String x = integerExpression(required(args, "x", lineNumber), lineNumber);
            String y = integerExpression(required(args, "y", lineNumber), lineNumber);
            int width = positive(required(args, "width", lineNumber), lineNumber, "width");
            int height = positive(required(args, "height", lineNumber), lineNumber, "height");
            int fill = color(required(args, "color", lineNumber), lineNumber);
            emit("draw_rect(" + x + ", " + y + ", " + width + ", " + height + ", " + cColor(fill) + ");");
            if (command.equals("window")) {
                int frame = color(args.getOrDefault("frame", "orange"), lineNumber);
                int frameHeight = Math.min(25, height);
                emit("draw_rect(" + x + ", " + y + ", " + width + ", " + frameHeight + ", " + cColor(frame) + ");");
                if (args.containsKey("title")) {
                    String title = cString(textValue(args.get("title"), lineNumber), lineNumber);
                    emit("draw_text(" + (x + 6) + ", " + (y + 6) + ", \"" + title + "\", 0x00FFFFFF, 1);");
                }
            }
        }

        private void compileButton(List<String> tokens, int lineNumber) throws CompileException {
            Map<String, String> args = parseArgs(tokens, 1, lineNumber);
            ensureOnly(args, lineNumber, "x", "y", "width", "height", "color", "id", "text", "on_click");
            String x = integerExpression(required(args, "x", lineNumber), lineNumber);
            String y = integerExpression(required(args, "y", lineNumber), lineNumber);
            int width = positive(required(args, "width", lineNumber), lineNumber, "width");
            int height = positive(required(args, "height", lineNumber), lineNumber, "height");
            int fill = color(required(args, "color", lineNumber), lineNumber);
            emit("draw_rect(" + x + ", " + y + ", " + width + ", " + height + ", " + cColor(fill) + ");");
            if (args.containsKey("text")) {
                String label = textValue(args.get("text"), lineNumber);
                String cLabel = cString(label, lineNumber);
                emit("draw_text(" + x + " + (" + width + " - text_width(\"" + cLabel + "\", 1)) / 2, "
                    + y + " + (" + height + " - 7) / 2, \"" + cLabel + "\", 0x00FFFFFF, 1);");
            }
            String id = args.get("id");
            String callback = args.get("on_click");
            if (callback != null && id == null) throw error(lineNumber, "`on_click` requires a button `id`");
            if (id != null) {
                int buttonX = integer(x, lineNumber);
                int buttonY = integer(y, lineNumber);
                if (!id.matches("[A-Za-z_][A-Za-z0-9_-]*")) {
                    throw error(lineNumber, "Button id must use letters, digits, `_` or `-`");
                }
                if (!buttonIds.add(id)) throw error(lineNumber, "Duplicate button id `" + id + "`");
                if (callback != null) {
                    if (!IDENTIFIER.matcher(callback).matches()) {
                        throw error(lineNumber, "`on_click` must be a C-compatible function name");
                    }
                    callbacks.add(callback);
                }
                buttons.add(new Button(id, buttonX, buttonY, width, height, callback));
            }
        }

        private void compileProgressBar(List<String> tokens, int lineNumber) throws CompileException {
            Map<String, String> args = parseArgs(tokens, 1, lineNumber);
            ensureOnly(args, lineNumber, "x", "y", "width", "height", "value", "max", "color", "background");
            String x = integerExpression(required(args, "x", lineNumber), lineNumber);
            String y = integerExpression(required(args, "y", lineNumber), lineNumber);
            int width = positive(required(args, "width", lineNumber), lineNumber, "width");
            int height = positive(required(args, "height", lineNumber), lineNumber, "height");
            int value = integer(required(args, "value", lineNumber), lineNumber);
            int max = positive(required(args, "max", lineNumber), lineNumber, "max");
            if (value < 0 || value > max) throw error(lineNumber, "`value` must be between 0 and `max`");
            int background = color(args.getOrDefault("background", "gray"), lineNumber);
            int foreground = color(required(args, "color", lineNumber), lineNumber);
            emit("draw_rect(" + x + ", " + y + ", " + width + ", " + height + ", " + cColor(background) + ");");
            emit("draw_rect(" + x + ", " + y + ", " + ((long) width * value / max) + ", "
                + height + ", " + cColor(foreground) + ");");
        }

        private void compileText(List<String> tokens, int lineNumber) throws CompileException {
            Map<String, String> args = parseArgs(tokens, 1, lineNumber);
            ensureOnly(args, lineNumber, "x", "y", "value", "color", "size");
            String x = integerExpression(required(args, "x", lineNumber), lineNumber);
            String y = integerExpression(required(args, "y", lineNumber), lineNumber);
            int size = args.containsKey("size") ? positive(args.get("size"), lineNumber, "size") : 1;
            if (size > 8) throw error(lineNumber, "Text size cannot exceed 8");
            String value = cString(textValue(required(args, "value", lineNumber), lineNumber), lineNumber);
            emit("draw_text(" + x + ", " + y + ", \"" + value + "\", "
                + cColor(color(required(args, "color", lineNumber), lineNumber)) + ", " + size + ");");
        }

        private Map<String, String> parseArgs(List<String> tokens, int start, int lineNumber) throws CompileException {
            Map<String, String> args = new LinkedHashMap<>();
            for (int i = start; i < tokens.size(); i++) {
                String token = tokens.get(i);
                int equals = token.indexOf('=');
                if (equals <= 0 || equals == token.length() - 1) {
                    throw error(lineNumber, "Expected named parameter like `x=10`, got `" + token + "`");
                }
                String key = token.substring(0, equals);
                String value = token.substring(equals + 1);
                if (args.put(key, value) != null) throw error(lineNumber, "Duplicate parameter `" + key + "`");
            }
            return args;
        }

        private void ensureOnly(Map<String, String> args, int line, String... allowed) throws CompileException {
            Set<String> keys = new HashSet<>(Arrays.asList(allowed));
            for (String key : args.keySet()) {
                if (!keys.contains(key)) throw error(line, "Unknown parameter `" + key + "`");
            }
        }

        private String required(Map<String, String> args, String key, int line) throws CompileException {
            String value = args.get(key);
            if (value == null) throw error(line, "Missing required parameter `" + key + "`");
            return value;
        }

        private String integerExpression(String raw, int line) throws CompileException {
            String value = raw;
            if (value.startsWith("$")) {
                String name = value.substring(1);
                String loop = loopVariables.get(name);
                if (loop != null) return loop;
                value = constants.get(name);
                if (value == null) throw error(line, "Unknown variable `" + name + "`");
            }
            if (!value.matches("-?\\d+")) {
                throw error(line, "Expected an integer, got `" + raw + "`");
            }
            parseInt(value, line);
            return value;
        }

        private int integer(String raw, int line) throws CompileException {
            return parseInt(integerExpression(raw, line), line);
        }

        private int positive(String raw, int line, String name) throws CompileException {
            int value = integer(raw, line);
            if (value <= 0) throw error(line, "`" + name + "` must be greater than zero");
            return value;
        }

        private int color(String raw, int line) throws CompileException {
            String value = raw;
            if (constants.containsKey(value)) value = constants.get(value);
            else if (value.startsWith("$")) {
                String name = value.substring(1);
                value = constants.get(name);
                if (value == null) throw error(line, "Unknown color variable `" + name + "`");
            }
            if (value.startsWith("0x") || value.startsWith("0X")) {
                value = "#" + value.substring(2);
            }
            if (value.matches("#[0-9A-Fa-f]{6}")) {
                return Integer.parseInt(value.substring(1), 16);
            }
            Integer named = COLORS.get(value.toLowerCase());
            if (named == null) throw error(line, "Unknown color `" + raw + "`");
            return named;
        }

        private String textValue(String value, int line) throws CompileException {
            if (!value.matches("[\\x20-\\x7E\\n\\t]*")) {
                throw error(line, "Text supports printable ASCII characters only");
            }
            return value;
        }

        private String cString(String value, int line) throws CompileException {
            textValue(value, line);
            return value.replace("\\", "\\\\").replace("\"", "\\\"")
                .replace("\n", "\\n").replace("\t", "\\t");
        }

        private int parseInt(String value, int line) throws CompileException {
            try {
                return Integer.parseInt(value);
            } catch (NumberFormatException e) {
                throw error(line, "Integer is outside the supported range");
            }
        }

        private List<String> tokenize(String line, int lineNumber) throws CompileException {
            List<String> tokens = new ArrayList<>();
            StringBuilder token = new StringBuilder();
            boolean quoted = false;
            boolean escaped = false;
            for (int i = 0; i < line.length(); i++) {
                char ch = line.charAt(i);
                if (escaped) {
                    if (ch == 'n') token.append('\n');
                    else if (ch == 't') token.append('\t');
                    else token.append(ch);
                    escaped = false;
                } else if (quoted && ch == '\\') {
                    escaped = true;
                } else if (ch == '"') {
                    quoted = !quoted;
                } else if (Character.isWhitespace(ch) && !quoted) {
                    if (token.length() > 0) {
                        tokens.add(token.toString());
                        token.setLength(0);
                    }
                } else {
                    token.append(ch);
                }
            }
            if (quoted || escaped) throw error(lineNumber, "Unterminated quoted string");
            if (token.length() > 0) tokens.add(token.toString());
            if (tokens.isEmpty()) throw error(lineNumber, "Expected a command");
            return tokens;
        }

        private String stripComment(String line) {
            boolean quoted = false;
            boolean escaped = false;
            for (int i = 0; i + 1 < line.length(); i++) {
                char ch = line.charAt(i);
                if (escaped) escaped = false;
                else if (quoted && ch == '\\') escaped = true;
                else if (ch == '"') quoted = !quoted;
                else if (!quoted && ch == '/' && line.charAt(i + 1) == '/') return line.substring(0, i);
            }
            return line;
        }

        private String cColor(int color) {
            return String.format("0x%08X", color & 0xFFFFFF);
        }

        private void emit(String statement) {
            emitAt(statement, blocks.size());
        }

        private void emitAt(String statement, int depth) {
            body.append("    ".repeat(depth + 1)).append(statement).append('\n');
        }

        private CompileException error(int line, String message) {
            return new CompileException(line, message);
        }

        private String prelude() {
            StringBuilder c = new StringBuilder();
            c.append("/* Generated by OS-Lang v2.0. */\n")
                .append("typedef void (*OslangClickHandler)(void);\n")
                .append("typedef struct { const char *id; int x, y, width, height; OslangClickHandler on_click; } OslangButton;\n");
            for (String callback : callbacks) c.append("extern void ").append(callback).append("(void);\n");
            c.append("\nstatic unsigned int *framebuffer = (unsigned int *)0xFD000000;\n")
                .append("static int screen_width = 1024;\nstatic int screen_height = 768;\n\n")
                .append("static void draw_pixel(int x, int y, unsigned int color) {\n")
                .append("    if (x >= 0 && x < screen_width && y >= 0 && y < screen_height) framebuffer[y * screen_width + x] = color;\n")
                .append("}\n\n")
                .append("static void draw_rect(int x, int y, int width, int height, unsigned int color) {\n")
                .append("    if (width <= 0 || height <= 0) return;\n")
                .append("    for (int row = y; row < y + height; ++row)\n")
                .append("        for (int col = x; col < x + width; ++col) draw_pixel(col, row, color);\n")
                .append("}\n\n")
                .append("static void draw_line(int x1, int y1, int x2, int y2, unsigned int color) {\n")
                .append("    int dx = x2 >= x1 ? x2 - x1 : x1 - x2;\n")
                .append("    int sx = x1 < x2 ? 1 : -1;\n")
                .append("    int dy = y2 >= y1 ? y1 - y2 : y2 - y1;\n")
                .append("    int sy = y1 < y2 ? 1 : -1;\n")
                .append("    int error = dx + dy;\n")
                .append("    for (;;) {\n")
                .append("        draw_pixel(x1, y1, color);\n")
                .append("        if (x1 == x2 && y1 == y2) break;\n")
                .append("        int twice_error = 2 * error;\n")
                .append("        if (twice_error >= dy) { error += dy; x1 += sx; }\n")
                .append("        if (twice_error <= dx) { error += dx; y1 += sy; }\n")
                .append("    }\n}\n\n")
                .append("static void draw_circle(int cx, int cy, int radius, unsigned int color) {\n")
                .append("    for (int y = -radius; y <= radius; ++y)\n")
                .append("        for (int x = -radius; x <= radius; ++x)\n")
                .append("            if (x * x + y * y <= radius * radius) draw_pixel(cx + x, cy + y, color);\n")
                .append("}\n\n")
                .append(fontSource())
                .append("\nstatic void draw_deltakill_logo(int x, int y) {\n")
                .append("    draw_rect(x, y, 32, 32, 0x00D32F2F);\n")
                .append("    draw_rect(x + 10, y + 4, 14, 3, 0x000078D4);\n")
                .append("    draw_rect(x + 8, y + 6, 3, 8, 0x000078D4);\n")
                .append("    draw_rect(x + 10, y + 13, 13, 3, 0x000078D4);\n")
                .append("    draw_rect(x + 21, y + 15, 3, 9, 0x000078D4);\n")
                .append("    draw_rect(x + 8, y + 23, 14, 3, 0x000078D4);\n")
                .append("    draw_rect(x + 6, y + 21, 3, 3, 0x000078D4);\n")
                .append("    draw_pixel(x + 15, y + 8, 0x000078D4);\n")
                .append("    draw_rect(x + 16, y + 8, 1, 4, 0x000078D4);\n")
                .append("    draw_rect(x + 15, y + 11, 3, 1, 0x000078D4);\n")
                .append("    draw_rect(x + 15, y + 17, 3, 1, 0x000078D4);\n")
                .append("    draw_pixel(x + 15, y + 18, 0x000078D4);\n")
                .append("    draw_pixel(x + 17, y + 18, 0x000078D4);\n")
                .append("    draw_rect(x + 15, y + 20, 3, 1, 0x000078D4);\n")
                .append("}\n\n");
            return c.toString();
        }

        private String fontSource() {
            StringBuilder source = new StringBuilder();
            source.append("static const unsigned char oslang_font[37][7] = {\n");
            for (int i = 0; i < FONT.length; i++) {
                source.append("    {");
                for (int j = 0; j < FONT[i].length; j++) {
                    if (j > 0) source.append(", ");
                    source.append(FONT[i][j]);
                }
                source.append("}");
                source.append(i + 1 == FONT.length ? "\n" : ",\n");
            }
            source.append("};\n\n")
                .append("static int oslang_glyph_index(unsigned char ch) {\n")
                .append("    if (ch >= 'a' && ch <= 'z') ch = (unsigned char)(ch - 'a' + 'A');\n")
                .append("    if (ch >= 'A' && ch <= 'Z') return ch - 'A';\n")
                .append("    if (ch >= '0' && ch <= '9') return 26 + ch - '0';\n")
                .append("    return 36;\n}\n\n")
                .append("static void draw_char(int x, int y, unsigned char ch, unsigned int color, int scale) {\n")
                .append("    if (ch == ' ') return;\n")
                .append("    const unsigned char *glyph = oslang_font[oslang_glyph_index(ch)];\n")
                .append("    for (int row = 0; row < 7; ++row)\n")
                .append("        for (int col = 0; col < 5; ++col)\n")
                .append("            if (glyph[row] & (1 << (4 - col))) draw_rect(x + col * scale, y + row * scale, scale, scale, color);\n")
                .append("}\n\n")
                .append("static int text_width(const char *text, int scale) {\n")
                .append("    int length = 0;\n")
                .append("    while (text[length] && text[length] != '\\n') ++length;\n")
                .append("    return length == 0 ? 0 : (length * 6 - 1) * scale;\n}\n\n")
                .append("static void draw_text(int x, int y, const char *text, unsigned int color, int scale) {\n")
                .append("    int origin_x = x;\n")
                .append("    while (*text) {\n")
                .append("        if (*text == '\\n') { x = origin_x; y += 9 * scale; ++text; continue; }\n")
                .append("        draw_char(x, y, (unsigned char)*text, color, scale);\n")
                .append("        x += 6 * scale;\n")
                .append("        ++text;\n")
                .append("    }\n}\n\n");
            return source.toString();
        }

        private String buttonApi() {
            StringBuilder api = new StringBuilder("static const OslangButton oslang_buttons[] = {\n");
            if (buttons.isEmpty()) {
                api.append("    {0, 0, 0, 0, 0, (OslangClickHandler)0}\n");
            } else {
                for (Button button : buttons) {
                    api.append("    {\"").append(button.id).append("\", ")
                        .append(button.x).append(", ").append(button.y).append(", ")
                        .append(button.width).append(", ").append(button.height).append(", ")
                        .append(button.callback == null ? "(OslangClickHandler)0" : button.callback)
                        .append("},\n");
                }
            }
            api.append("};\n")
                .append("static const int oslang_button_count = ").append(buttons.size()).append(";\n")
                .append("const OslangButton *oslang_get_buttons(int *count) {\n")
                .append("    if (count) *count = oslang_button_count;\n")
                .append("    return oslang_buttons;\n}\n");
            return api.toString();
        }

    }
}

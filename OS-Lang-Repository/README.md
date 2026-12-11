# OS-Lang 2.0

OS-Lang is a small system-UI language that compiles `.os.lang` files into C drawing code for a 1024x768 framebuffer.

## Features

- Named colors and immutable `let` variables, referenced with `$name`.
- Text labels (ASCII letters, digits and spaces), panels, titled windows, buttons, circles and progress bars.
- `if` / `else` blocks and exclusive integer ranges with `for name in start..end`.
- C-compatible compile errors with source line numbers.
- Button metadata and callback declarations for an OS input layer to consume.
- VS Code syntax highlighting for `.os.lang`.

## Build the native compiler

Requires a C99 compiler and GNU Make:

```sh
make
./build/oslang --version
./build/oslang check examples/kernel.os.lang
./build/oslang build examples/kernel.os.lang -o translated_kernel.c
```

If `-o` is omitted, the compiler writes a `.c` file next to the input. Run `sudo make install` to install the `oslang` command under `/usr/local/bin`.

### Windows

A prebuilt `oslang.exe` is included in this folder. Open PowerShell in `OS-Lang-Repository` and run:

```powershell
.\oslang.exe --version
.\oslang.exe check .\examples\kernel.os.lang
.\oslang.exe build .\examples\kernel.os.lang -o .\translated_kernel.c
```

No separate C compiler or `make` is needed to use the included Windows executable.

The generated C contains framebuffer drawing helpers and an `_main` entry point. The target OS still supplies framebuffer and platform-specific startup/runtime support.

## Language examples

```text
let panel_x = 160
color accent = #0078D4

window x=$panel_x y=100 width=500 height=360 color=gray frame=accent title="SETTINGS"
text x=180 y=150 value="WELCOME" color=white size=2
button id=save x=180 y=220 width=140 height=40 color=accent text="Save" on_click=save_settings
progress_bar x=180 y=290 width=300 height=12 value=3 max=5 color=green

if true {
    circle x=520 y=160 radius=12 color=yellow
} else {
    pixel x=520 y=160 color=red
}

for i in 0..20 {
    pixel x=$i y=500 color=accent
}
```

`for` ranges include the start and exclude the end. Coordinates can use integer literals or `$variable` references. Colors can be named (`blue`, `slate`, `green`, etc.) or written as `#RRGGBB`. Text is rendered with a built-in 5x7 bitmap font; unsupported characters display as `?`.

### Commands

- `background color=slate` and `taskbar color=black` (the legacy positional forms still work).
- `pixel`, `line`, `circle`, `text`, `panel`, `window`, `button`, and `progress_bar`.
- `window` and `panel` require `x`, `y`, `width`, `height`, and `color`; windows also accept `frame` and `title`.
- `button` requires `x`, `y`, `width`, `height`, and `color`; optional `id`, `text`, and `on_click` add a label and event metadata.

`on_click` names an OS-provided C function. The compiler emits declarations plus `oslang_get_buttons(int *count)`, which exposes button bounds and callback pointers. The target OS must implement pointer hit-testing and invoke callbacks; OS-Lang does not emulate input hardware.

## VS Code

Install the included `oslang-support-2.0.0.vsix` from VS Code's Extensions view using **Install from VSIX**, then reload VS Code.

## Tests

Run `make test` to build the native compiler, validate the example, compile its generated C, and check diagnostics.

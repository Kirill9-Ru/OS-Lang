# OS-Lang

OS-Lang 2.0 is a small system-UI language compiled to C drawing code. The maintained source, Windows executable, examples, VS Code extension, and tests are in [`OS-Lang-Repository/`](OS-Lang-Repository/).

On Windows, open `OS-Lang-Repository` in PowerShell and run `.\oslang.exe build .\examples\kernel.os.lang -o .\translated_kernel.c`. No compiler installation is needed.

See [`OS-Lang-Repository/README.md`](OS-Lang-Repository/README.md) for language syntax, compiler instructions, and the callback interface used by an OS input layer.

The root-level ZIP files are distributable copies of the compiler, source, and VS Code extension.

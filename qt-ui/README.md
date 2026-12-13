# p7zip Qt interface

This is a separate Qt Widgets interface for macOS and Linux. It uses the
project's `7zz` executable for archive operations; it does not depend on the
Windows interface. Qt 5.15 and a C++11 compiler are required.

## Build

From the repository root:

```sh
make -C qt-ui -j4
```

On macOS, run `open qt-ui/build/p7zip-gui.app`; on Linux, run
`./qt-ui/build/p7zip-gui`.
The app requires an independently built or installed `7zz`. To build the
project's engine, run `make -f makefile.gcc` in `CPP/7zip/Bundles/Alone2`;
the executable is written to `_o/7zz`. The interface searches for a configured
executable, `P7ZIP_7ZZ`, `7zz` beside the application executable, and then
`7zz` or `7z` on `PATH`, in that order. Use Settings to select an executable
explicitly. Available formats depend on the selected engine and its codecs.

## Usage and limitations

- Open an archive and select folders in the tree to browse its contents.
- Select a file and press Space to preview it. On macOS, the file opens in
  Quick Look; on Linux, text and images up to 10 MiB use the built-in preview.
- Previewed files are extracted to temporary storage. On macOS, they remain
  there until the Quick Look process exits.
- Create archives from files in one folder or from an entire folder.
- Extraction preserves paths and skips existing files. Cancelling an operation
  may leave a partially written archive or extracted files.
- Password prompts and encrypted archives are not supported by this interface.
  Use the command line for these operations.
- The tree is based on the `7z l -slt` textual listing. Archive names containing
  newlines cannot be represented reliably by this listing format.

## Tests

From the repository root:

```sh
make -C qt-ui test
```

The GUI test uses `7zz` or `7z` on `PATH`, or the executable specified by
`P7ZIP_TEST_ENGINE`. It is skipped if no compatible executable is available.
Set `QMAKE` or `BUILD_DIR` when invoking make to choose a different qmake or
build directory. Run `make -C qt-ui clean` to remove generated object files.
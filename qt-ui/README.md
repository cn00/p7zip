# p7zip Qt interface

This is a separate Qt Widgets interface for macOS, Linux and Windows. It uses the
project's `7zz` executable for archive operations; it does not depend on the
Windows interface. Qt 5.15 and a C++11 compiler are required.

## Build

From the repository root:

```sh
make -C qt-ui -j4
```

To also build and bundle the project's `7zz` beside the application executable:

```sh
make -C qt-ui -j4 7zz
```

On macOS, run `open qt-ui/build/p7zip-gui.app`; on Linux, run
`./qt-ui/build/p7zip-gui`.
The macOS app declares common archive types for Finder's Open With menu. If it
does not appear, move the app to Applications and open it once, or register it
with `/System/Library/Frameworks/CoreServices.framework/Frameworks/LaunchServices.framework/Support/lsregister -f /path/to/p7zip-gui.app`.
The app does not change default file associations.
On Windows, the CI GUI ZIP contains `p7zip-gui.exe`, `7zz.exe`, and the Qt 5 runtime;
extract the ZIP and run `p7zip-gui.exe`.
The Linux CI GUI archive contains `p7zip-gui` and `7zz` in the same directory;
run `./p7zip-gui` after extraction. It requires the system Qt 5 Widgets runtime
and a Qt platform plugin; the Qt libraries are not bundled.
The interface searches for a configured
executable, `P7ZIP_7ZZ`, `7zz` beside the application executable, and then
`7zz` or `7z` on `PATH`, in that order. Use Settings to select an executable
explicitly. Available formats depend on the selected engine and its codecs.

## Usage and limitations

- Open an archive and select folders in the tree to browse its contents.
- Drop one supported archive onto an empty window to open it. With an archive
  open, drop local files to add them to the currently selected folder. Dropping
  folders is not supported; on Windows, files are temporarily copied while adding.
- Select a file and press Space to preview it. On macOS, the file opens in
  Quick Look; on Linux, text and images up to 10 MiB use the built-in preview.
- Previewed files are extracted to temporary storage. On macOS, they remain
  there until the Quick Look process exits.
- Create archives from files in one folder or from an entire folder.
- Add files or a folder to the archive root. Existing names prompt for Overwrite,
  Skip or Cancel; files chosen together must be in the same source folder.
- Select files or folders in the list (or a folder in the tree) to delete them
  from the archive after confirmation. Folder deletion includes its children.
- Drag selected list items to a file manager to extract copies. Keep holding
  the mouse button while the selected items are prepared; temporary files are
  removed when the application exits. Folders containing symbolic links cannot
  be dragged out.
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
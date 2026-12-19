# StockZero Kivy Android UI

This is an alternative to the WebView HTML interface. It uses:

- Kivy for the Android graphical interface.
- python-chess for legal moves, board state, FEN, checkmate and promotion.
- StockZero as the playing engine through UCI.

## Current status

The Kivy board is implemented and can play legal two-player games. The
"Play vs StockZero" option expects a separately packaged Android ARM64
StockZero UCI executable at:

`/data/data/com.stockzero.kivy/files/stockzero`

The existing `libstockzero.so` JNI library is **not** a UCI executable and
cannot be used by this adapter as-is. The engine binary and NNUE still need
to be packaged and connected before engine play works.

## Build

Buildozer is normally run on a supported Linux environment, not directly
inside the Android app. From this directory on Linux:

```bash
python3 -m pip install --user buildozer
buildozer android debug
```

The resulting debug APK is placed under `bin/`.

This folder does not replace or delete the existing `android/app` Gradle
project or its HTML/WebView UI. Both approaches remain in the repository.

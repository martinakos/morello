# Building Morello

Morello needs Qt 6.4 or later, a C++17 compiler and CMake 3.18.

## Ubuntu 24.04 and later, Debian 12 and later

```sh
sudo apt install build-essential cmake ninja-build pkgconf perl \
    qt6-base-dev qt6-svg-dev qt6-tools-dev qt6-tools-dev-tools qt6-l10n-tools \
    libsqlite3-dev libxml2-dev libuchardet-dev libcairo2-dev libpango1.0-dev libhunspell-dev
git submodule update --init src/syntax-highlighting tests/googletest
cmake -S . -B build -G Ninja
cmake --build build
./build/morello
```

On Ubuntu 24.04 and Debian 12 the SVG package is called `libqt6svg6-dev`.

## Options

| Option | Default | Meaning |
|---|---|---|
| `-DUSE_NCNN=ON` | off | Text recognition in images. Needs `libopencv-dev` and the submodules `src/ncnn` and `src/paddleocr_ncnn` |
| `-DBUILD_TESTING=OFF` | on | Do not build the tests |
| `-DUSE_NLS=OFF` | on | Do not build the translations |
| `-DWITH_ASAN=ON` | off | Build with AddressSanitizer |

## Tests

The tests open no window. They use the `offscreen` platform of Qt:

```sh
ctest --test-dir build
```

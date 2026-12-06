# Maintainer: Findowry
pkgname=gsr-qt
pkgver=1.0.0
pkgrel=1
pkgdesc='Desktop Qt6 interface for GPU Screen Recorder'
arch=('x86_64')
url='https://github.com/Findowry/gsr-qt'
license=('GPL-3.0-or-later')
depends=('gpu-screen-recorder' 'qt6-base' 'qt6-svg')
makedepends=('cmake' 'ninja' 'qt6-tools')
source=()
sha256sums=()

build() {
    cmake -S "$startdir" -B "$srcdir/build" \
        -G Ninja \
        -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_INSTALL_PREFIX=/usr
    cmake --build "$srcdir/build"
}

check() {
    ctest --test-dir "$srcdir/build" --output-on-failure
}

package() {
    DESTDIR="$pkgdir" cmake --install "$srcdir/build"
}

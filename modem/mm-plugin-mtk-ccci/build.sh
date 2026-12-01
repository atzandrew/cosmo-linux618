#!/bin/sh
# Build the mtk-ccci plugin against Debian trixie's ModemManager, configured as
# the Debian package is. Output: /out/libmm-plugin-mtk-ccci.so (+ the full debs).
set -e
export DEBIAN_FRONTEND=noninteractive
sed -i 's/^Types: deb$/Types: deb deb-src/' /etc/apt/sources.list.d/debian.sources
apt-get -q update >/dev/null
apt-get -q -y install --no-install-recommends dpkg-dev devscripts >/dev/null
cd /build
apt-get -q source modemmanager >/dev/null
apt-get -q -y build-dep modemmanager >/dev/null
cd modemmanager-*/
mkdir -p src/plugins/mtk-ccci
cp /plugin/*.c /plugin/*.h /plugin/meson.build /plugin/77-mm-mtk-ccci.rules src/plugins/mtk-ccci/
python3 - <<'PY'
p = "src/plugins/meson.build"; s = open(p).read()
a = "foreach plugin_name, plugin_data: plugins"
assert a in s
open(p, "w").write(s.replace(a, "subdir('mtk-ccci')\n" + a, 1))
PY
dpkg-parsechangelog -S Version
DEB_BUILD_OPTIONS="nocheck nodoc parallel=$(nproc)" dpkg-buildpackage -b -uc -us > /out/build.log 2>&1 || { tail -40 /out/build.log; exit 1; }
find . -name "libmm-plugin-mtk-ccci.so" | head -1 | xargs -I{} cp {} /out/
cp ../*.deb /out/ 2>/dev/null || true
ls -la /out

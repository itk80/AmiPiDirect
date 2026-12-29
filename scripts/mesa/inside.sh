#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -eu
mkdir -p /b
cd /src
sha256sum -c /tools/mesa.sha256
cd /b
mkdir mesa
tar -xJf /src/mesa-26.3.3.tar.xz -C mesa --strip-components=1
  meson setup out mesa --prefix=/b/inst --libdir=lib -Dbuildtype=release -Db_ndebug=true \
    -Dgallium-drivers=v3d -Dvulkan-drivers= -Dplatforms= -Dglx=disabled -Degl=enabled -Dgbm=enabled \
    -Dgles1=disabled -Dgles2=enabled -Dopengl=true -Dllvm=disabled -Dtools=drm-shim \
    -Dshader-cache=disabled -Dzstd=disabled -Dxmlconfig=disabled -Dvalgrind=disabled -Dlibunwind=disabled \
    -Dglvnd=disabled -Dvideo-codecs= -Dgallium-va=disabled
ninja -C out -j "${JOBS:-5}" install
sh /gl/test/run.sh /o > /o/scene.log
cat /o/scene.log
grep -q '^PASS gl ring:' /o/scene.log
  L=/lib/aarch64-linux-gnu; I=/b/inst/lib; S=sys/dev/char/226:128/device; T=/tmp/b; mkdir -p $T; : > $T/empty
  printf "DRIVER=v3d\nOF_NAME=v3d\nOF_FULLNAME=/axi/v3d@2000000\nOF_COMPATIBLE_0=brcm,2712-v3d\nOF_COMPATIBLE_N=1\nMODALIAS=of:Nv3dT(null)Cbrcm,2712-v3d\n" > $T/uevent
  set -- init=/o/server LICENSES.txt=/tools/LICENSES.txt lib/ld-linux-aarch64.so.1=/lib/ld-linux-aarch64.so.1
  for n in libc.so.6 libm.so.6 libdrm.so.2 libz.so.1 libexpat.so.1 libstdc++.so.6 libgcc_s.so.1; do set -- "$@" lib/aarch64-linux-gnu/$n=$L/$n; done
  for n in libEGL.so.1 libgbm.so.1 libgallium-26.3.3.so; do set -- "$@" lib/aarch64-linux-gnu/$n=$I/$n; done
  python3 /tools/archive.py /o/gl.tar "$@" b/inst/lib/gbm/dri_gbm.so=$I/gbm/dri_gbm.so dev/dri/renderD128@226:128 dev/amipi603-gl@240:0 \
    $S/uevent=$T/uevent "$S/subsystem->../../../../bus/platform" $S/drm/renderD128/dev=$T/empty

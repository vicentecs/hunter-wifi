# PlatformIO pre-script: compress web/*.html into data/<name>.gz.
# ESPAsyncWebServer sends "/index.html.gz" as a gzipped response when
# "/index.html" is missing, so the page travels at about a third of its size.
import gzip, os

Import("env")  # noqa: F821  (provided by PlatformIO)

root = env.subst("$PROJECT_DIR")  # noqa: F821
src_dir = os.path.join(root, "web")
out_dir = os.path.join(root, "data")

for name in sorted(os.listdir(src_dir)):
    src = os.path.join(src_dir, name)
    dst = os.path.join(out_dir, name + ".gz")
    with open(src, "rb") as f:
        raw = f.read()
    packed = gzip.compress(raw, compresslevel=9, mtime=0)
    old = open(dst, "rb").read() if os.path.exists(dst) else None
    if packed != old:
        with open(dst, "wb") as f:
            f.write(packed)
        print("gzip_web: %s %d -> %d bytes" % (name, len(raw), len(packed)))

# Firmware version = build time, written to a header only device.cpp includes,
# so a new version recompiles one file instead of the whole project.
import time as _time
_ver = _time.strftime("%y.%m.%d.%H%M")
_hdr = os.path.join(root, "include", "fw_version.h")
with open(_hdr, "w") as f:
    f.write('#define FW_VERSION "%s"\n' % _ver)

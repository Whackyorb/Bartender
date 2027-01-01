"""Package the plugin without game assets or settings."""
from pathlib import Path
from shutil import which
from subprocess import check_output
import sys
from zipfile import ZipFile, ZipInfo, ZIP_DEFLATED
from zlib import crc32


def compact_release(path, plugin, source, data, compressor):
    # Zopfli produces a standard Deflate stream. Use zipfile for both the
    # local header and the central directory without compressing it twice.
    compressed = check_output([compressor, "-c", "--deflate", source])
    entry = ZipInfo(plugin)
    entry.compress_type = ZIP_DEFLATED
    entry.file_size = len(data)
    entry.compress_size = len(compressed)
    entry.CRC = crc32(data)
    entry.header_offset = 0
    with open(path, "wb") as output:
        output.write(entry.FileHeader())
        output.write(compressed)
        with ZipFile(output, "w") as archive:
            archive.filelist.append(entry)


def package(path, dll):
    source = Path(dll)
    plugin = "F4SE/Plugins/Bartender.dll"
    data = source.read_bytes()
    if source.parent.name != "diagnostics" and (compressor := which("zopfli")):
        compact_release(path, plugin, source, data, compressor)
    else:
        with ZipFile(path, "w") as archive:
            archive.writestr(ZipInfo(plugin), data, ZIP_DEFLATED, compresslevel=9)
    with ZipFile(path) as archive:
        if archive.namelist() != [plugin] or archive.read(plugin) != data:
            raise ValueError("Invalid mod archive")


if __name__ == "__main__":
    package(sys.argv[1], sys.argv[2])

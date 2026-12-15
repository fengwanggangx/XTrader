"""Package a local Release for a clean, loopback-only desktop acceptance run."""
import argparse
import hashlib
from pathlib import Path
from zipfile import ZIP_DEFLATED, ZipFile


def package(destination, port):
    release = Path(__file__).resolve().parents[1] / "XTrader/exec/Release"
    required = ["XTrader.exe", "platforms/qwindows.dll", "sql/table_create.sql",
                "sql/table_header.sql", "Qt6Widgets.dll", "sqlite3.dll"]
    files = {release / name for name in required}
    for folder in ("", "generic", "iconengines", "imageformats", "networkinformation",
                   "platforms", "styles", "tls"):
        files.update((release / folder).glob("*.dll"))
    config = (f"[Server]\nhost0 = Simulation_127.0.0.1_{port}_1\n\n"
              "[Sqlite]\ndb_name = user.db\npool_size = 4\n")
    with ZipFile(destination, "x", compression=ZIP_DEFLATED) as archive:
        for path in sorted(files):
            archive.write(path, path.relative_to(release).as_posix())
        archive.writestr("ini/system.ini", config)
    with ZipFile(destination) as archive:
        if archive.testzip() is not None:
            raise RuntimeError("ZIP integrity check failed")
    print(hashlib.sha256(destination.read_bytes()).hexdigest(), destination)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("destination", type=Path)
    parser.add_argument("--port", type=int, default=49081)
    args = parser.parse_args()
    if not 1 <= args.port <= 65535:
        parser.error("invalid port")
    package(args.destination, args.port)

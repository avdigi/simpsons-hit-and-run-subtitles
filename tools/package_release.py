"""Create a player ZIP containing only the files listed below."""
from pathlib import Path
from zipfile import ZIP_DEFLATED, ZipFile
import argparse
import hashlib

ROOT = Path(__file__).resolve().parents[1]
RUNTIME_FILES = (
    "d3d8.dll",
    "Subtitles/settings.ini",
    "Subtitles/tracks.tsv",
    "Subtitles/pages.tsv",
    "Subtitles/movies.tsv",
    "Subtitles/signatures.bin",
)
NOTICES = (
    "LLVM.txt",
    "COPYING.MinGW-w64.txt",
    "COPYING.MinGW-w64-runtime.txt",
    "COPYING.winpthreads.txt",
)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path, help="path to a new ZIP file")
    args = parser.parse_args()
    files = {name: ROOT / "package" / name for name in RUNTIME_FILES}
    files["README.md"] = ROOT / "README.md"
    files["docs/subtitles-in-action.png"] = ROOT / "docs/subtitles-in-action.png"
    files.update({f"third-party/{name}": ROOT / "third-party" / name for name in NOTICES})
    for source in files.values():
        if not source.is_file() or source.stat().st_size == 0:
            parser.error(f"missing or empty release input: {source}")

    args.output.parent.mkdir(parents=True, exist_ok=True)
    with ZipFile(args.output, "x", compression=ZIP_DEFLATED, compresslevel=9) as archive:
        for name, source in files.items():
            archive.write(source, name)

    digest = hashlib.sha256(args.output.read_bytes()).hexdigest()
    print(f"{digest}  {args.output.name}")


if __name__ == "__main__":
    main()

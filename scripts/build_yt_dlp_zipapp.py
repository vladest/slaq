#!/usr/bin/env python3
"""Build a standalone executable yt-dlp zipapp from the third_party/yt-dlp submodule
without modifying any files inside the submodule directory."""

import io
import os
import stat
import subprocess
import sys
import tempfile
import zipfile
from pathlib import Path


def main() -> int:
    if len(sys.argv) != 3:
        print(f"Usage: {sys.argv[0]} <yt-dlp-source-dir> <output-path>", file=sys.stderr)
        return 2

    src_dir = Path(sys.argv[1]).resolve()
    out_path = Path(sys.argv[2]).resolve()
    pkg_dir = src_dir / "yt_dlp"
    if not (pkg_dir / "__main__.py").is_file():
        print(f"yt-dlp sources not found at {pkg_dir}", file=sys.stderr)
        return 1

    out_path.parent.mkdir(parents=True, exist_ok=True)

    # Generate lazy_extractors.py into a temporary file so the submodule stays clean
    lazy_extractors_bytes = None
    lazy_script = src_dir / "devscripts" / "make_lazy_extractors.py"
    if lazy_script.is_file():
        with tempfile.TemporaryDirectory() as tmpdir:
            lazy_out = Path(tmpdir) / "lazy_extractors.py"
            res = subprocess.run(
                [sys.executable, str(lazy_script), str(lazy_out)],
                cwd=str(src_dir),
                stdout=subprocess.PIPE,
                stderr=subprocess.PIPE,
                text=True,
            )
            if res.returncode == 0 and lazy_out.is_file():
                lazy_extractors_bytes = lazy_out.read_bytes()
            else:
                print(
                    f"Warning: make_lazy_extractors.py skipped ({res.stderr.strip()})",
                    file=sys.stderr,
                )

    buf = io.BytesIO()
    with zipfile.ZipFile(buf, "w", compression=zipfile.ZIP_DEFLATED) as zf:
        for root, dirs, files in os.walk(pkg_dir):
            dirs[:] = sorted(d for d in dirs if d != "__pycache__" and not d.startswith("."))
            root_path = Path(root)
            for fname in sorted(files):
                if not (fname.endswith(".py") or fname.endswith(".js")):
                    continue
                fpath = root_path / fname
                rel = fpath.relative_to(src_dir).as_posix()
                if rel == "yt_dlp/__main__.py":
                    continue
                if rel == "yt_dlp/extractor/lazy_extractors.py" and lazy_extractors_bytes is not None:
                    continue
                zf.write(fpath, arcname=rel)

        if lazy_extractors_bytes is not None:
            zf.writestr("yt_dlp/extractor/lazy_extractors.py", lazy_extractors_bytes)

        zf.write(pkg_dir / "__main__.py", arcname="__main__.py")

    tmp_out = out_path.with_suffix(out_path.suffix + ".tmp")
    with open(tmp_out, "wb") as f:
        f.write(b"#!/usr/bin/env python3\n")
        f.write(buf.getvalue())

    os.chmod(
        tmp_out,
        stat.S_IRUSR | stat.S_IWUSR | stat.S_IXUSR
        | stat.S_IRGRP | stat.S_IXGRP
        | stat.S_IROTH | stat.S_IXOTH,
    )
    os.replace(tmp_out, out_path)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

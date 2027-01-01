from pathlib import Path
import sys
import tempfile

sys.path.insert(0, ".")
from tools.check_source import check_images

with tempfile.TemporaryDirectory() as tmp:
    root = Path(tmp)
    (root / "docs").mkdir()
    (root / "docs/image.png").write_bytes(b"fixture")
    for path in ["docs/image.png", "docs/MISSING.png", "docs/Image.png", "Docs/image.png"]:
        (root / "README.md").write_text(f"![Overview]({path})")
        try:
            assert check_images(root) == 1
        except ValueError:
            assert path != "docs/image.png"
        else:
            assert path == "docs/image.png"
print("PASS missing and case-sensitive README image checks")

"""Disposable NTFS experiment for verified staging and interruption recovery."""
from hashlib import file_digest
import os
from pathlib import Path
import shutil
from tempfile import TemporaryDirectory
from time import perf_counter
from uuid import uuid4


def fingerprint(path):
    with path.open("rb") as source:
        return file_digest(source, "sha256").digest()


def main():
    with TemporaryDirectory(prefix="phase5a sync ") as temporary:
        root = Path(temporary)
        card = root / "simulated card"
        card.mkdir()
        source = root / "source.bin"
        block = os.urandom(1024 * 1024)
        with source.open("xb") as out:
            for _ in range(64):
                out.write(block)
        expected = fingerprint(source)
        protected = card / "unrelated.srm"
        protected.write_bytes(b"synthetic save sentinel")
        target = card / "Episode \u00e9.mp4"
        staged = card / ".phase5a.partial"
        identity = card / ".identity"
        identity.write_text(str(uuid4()), encoding="ascii")
        clone = root / "simulated clone"
        clone.mkdir()
        shutil.copyfile(identity, clone / identity.name)
        assert len({path.read_bytes() for path in (identity, clone / identity.name)}) == 1
        print("duplicate identity observable across two simulated roots")

        with staged.open("xb") as out:
            out.write(block)
            out.flush()
            os.fsync(out.fileno())
        assert fingerprint(staged) != expected and not target.exists()
        staged.unlink()

        started = perf_counter()
        with source.open("rb") as incoming, staged.open("xb") as out:
            shutil.copyfileobj(incoming, out, length=len(block))
            out.flush()
            os.fsync(out.fileno())
        assert fingerprint(staged) == expected
        staged.rename(target)
        assert fingerprint(target) == expected
        assert protected.read_bytes() == b"synthetic save sentinel"
        assert not staged.exists()
        print(f"64 MiB copy, flush, verify, publish and reverify: {perf_counter()-started:.3f}s")
        print("partial rejected; retry verified; unrelated file preserved")


if __name__ == "__main__":
    main()

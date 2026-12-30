"""The version that names the packages has to be the one the programs print."""

import runpy
import tempfile
import unittest
from pathlib import Path

api = runpy.run_path(str(Path(__file__).with_name("version")))


class VersionTests(unittest.TestCase):
    def test_tag_names_the_version(self):
        current = api["version"]()
        api["main"]([f"v{current}"])
        for tag in (current, "v0.0.0", f"v{current}-rc1"):
            with self.assertRaisesRegex(ValueError, "does not name"):
                api["main"]([tag])

    def test_programs_have_to_agree(self):
        with tempfile.TemporaryDirectory() as folder:
            for name, version in zip(api["SOURCES"], ("1.2.3", "1.2.4")):
                path = Path(folder, name)
                path.parent.mkdir(parents=True)
                path.write_text(f'const VERSION: str = "{version}"\n')
            with self.assertRaisesRegex(ValueError, "disagree"):
                api["version"](Path(folder))


if __name__ == "__main__":
    unittest.main()

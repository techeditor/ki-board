"""
PlatformIO pre-build script: inject FW_VERSION_MAJOR/MINOR/PATCH macros.

Reads version from a VERSION file in project root (format: "MAJOR.MINOR.PATCH").
Falls back to 0.1.0 if the file doesn't exist.
"""
Import("env")
import os

version_file = os.path.join(env.subst("$PROJECT_DIR"), "VERSION")

major, minor, patch = 0, 1, 0
if os.path.isfile(version_file):
    try:
        with open(version_file, "r") as f:
            parts = f.read().strip().split(".")
            if len(parts) >= 3:
                major, minor, patch = int(parts[0]), int(parts[1]), int(parts[2])
    except (ValueError, IOError):
        pass

env.Append(CPPDEFINES=[
    ("FW_VERSION_MAJOR", major),
    ("FW_VERSION_MINOR", minor),
    ("FW_VERSION_PATCH", patch),
])

print(f"  Firmware version: {major}.{minor}.{patch}")

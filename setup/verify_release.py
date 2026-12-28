"""Verify release inputs and stage the eight packages for GitHub Releases."""

import argparse
import hashlib
from pathlib import Path
import plistlib
import re
import shutil
import subprocess
import sys

APP = "apk-icon-editor-reborn"
TITLE = "APK Icon Editor Reborn"
ROOT = Path(__file__).resolve().parents[1]


def require(condition, message):
    if not condition:
        raise ValueError(message)


def rpm_version(version):
    base, _, beta = version.partition("-")
    return base, f"0.{beta}" if beta else "1"


def check_plist(data, version):
    info = plistlib.loads(data)
    for key in ("CFBundleVersion", "CFBundleShortVersionString"):
        require(info.get(key) == version, f"{key} must be {version}")
    require(info.get("CFBundleExecutable") == APP, "Wrong CFBundleExecutable")


def check_sources(root, version, tag):
    require(re.fullmatch(r"[0-9]+\.[0-9]+\.[0-9]+(?:-beta[0-9]+(?:\.[0-9]+)*)?", version),
            f"Invalid version: {version}")
    if tag is not None:
        require(tag == f"v{version}", f"Expected tag v{version}, got {tag}")

    def read(path):
        return (root / path).read_text(encoding="utf-8")

    def check_line(path, prefix, value):
        matches = [line[len(prefix):].strip() for line in read(path).splitlines()
                   if line.startswith(prefix)]
        require(matches == [value], f"{path}: expected {prefix}{value}, got {matches}")

    base, revision = rpm_version(version)
    pro = "src/apk-icon-editor.pro"
    check_line(pro, "TARGET =", APP)
    check_line(pro, "VERSION =", base)
    check_line(pro, "APP_VERSION =", version)
    check_line(".github/workflows/build.yml", "  APP_VERSION:", version)

    nsis = "setup/win32/setup.nsi"
    for part, number in zip(("MAJOR", "MINOR", "PATCH"), base.split(".")):
        check_line(nsis, "!define VERSION" + part + " ", number)
    check_line(nsis, "!define VERSION ", '"${VERSIONMAJOR}.${VERSIONMINOR}.${VERSIONPATCH}"')
    check_line(nsis, "!define VERSIONDISPLAY ", '"${VERSION}' + version[len(base):] + '"')
    check_line("setup/macosx/BUILD.command", "APP_VERSION=", '"${APP_VERSION:-' + version + '}"')
    check_plist((root / "deploy/macosx/Info.plist").read_bytes(), version)

    deb = version.replace("-", "~")
    check_line("setup/linux/deb/build.sh", "VERSION=", f'"{deb}"')
    require(read("setup/linux/deb/debian/changelog").startswith(f"{APP} ({deb}-1) "),
            f"Debian changelog must start with {APP} ({deb}-1)")
    check_line("setup/linux/rpm/build.sh", "APP_VERSION=", f'"{version}"')
    spec = "setup/linux/rpm/apk-icon-editor.spec"
    check_line(spec, "%global app_version ", version)
    check_line(spec, "Name:", APP)
    check_line(spec, "Version:", base)
    check_line(spec, "Release:", revision + "%{?dist}")
    latest = read(spec).partition("%changelog\n")[2].lstrip().partition("\n")[0]
    require(latest.endswith(f" - {base}-{revision}"), "Wrong RPM changelog version")

    history = read("deploy/general/versions.txt")
    first = history.partition("\n## ")[2].partition("\n## ")[0]
    heading, _, changes = first.partition("\n")
    require(heading == version and changes.startswith("* ") and changes[2:].strip(),
            f"versions.txt must start with changes for {version}")
    notes = read(f"docs/release-notes/v{version}.md")
    title, _, body = notes.partition("\n")
    require(title == f"# {TITLE} v{version}" and body.strip(),
            f"Missing or incorrect release notes for v{version}")
    return history


def package_names(version):
    base, revision = rpm_version(version)
    prefix = f"{APP}_{version}_"
    names = {
        prefix + "win64.zip": "windows",
        prefix + "linux-x86_64.tar.gz": "linux",
        prefix + "amd64.deb": "deb",
        f"{APP}-{base}-{revision}.fc40.x86_64.rpm": "rpm",
    }
    for arch in ("x86_64", "arm64"):
        for suffix in ("app.zip", "dmg"):
            names[f"{prefix}macos-{arch}.{suffix}"] = arch
    return names


def collect_packages(directory, expected):
    # Keep artifact directories separate until duplicate basenames have been rejected.
    packages = {}
    for path in directory.rglob("*"):
        require(not path.is_symlink(), f"Unexpected symlink: {path}")
        if path.is_dir():
            continue
        require(path.name in expected, f"Unexpected package: {path}")
        require(path.name not in packages, f"Duplicate package: {path.name}")
        require(path.is_file() and path.stat().st_size, f"Empty package: {path}")
        packages[path.name] = path
    missing = expected.keys() - packages.keys()
    require(not missing, "Missing packages: " + ", ".join(sorted(missing)))
    return packages


def archive(path, kind, version):
    # List and stream specific files only. Do not mount the image or unpack links.
    if path.suffix == ".dmg":
        seven_zip = shutil.which("7zz") or "7z"
        listing = subprocess.check_output([seven_zip, "l", "-ba", "-slt", path])
        paths = [line[7:] for line in listing.decode().splitlines() if line.startswith("Path = ")]

        def read(member):
            return subprocess.check_output([seven_zip, "x", "-so", "-bsp0", path, member])
    else:
        source, payload = path, None
        if kind == "deb":
            control = subprocess.check_output(["bsdtar", "-xOf", path, "control.tar.*"])
            fields = subprocess.check_output(["bsdtar", "-xOf", "-", "./control"], input=control)
            for field in (f"Package: {APP}", f"Version: {version.replace('-', '~')}-1", "Architecture: amd64"):
                require(field in fields.decode().splitlines(), f"Debian metadata: expected {field}")
            source = "-"
            payload = subprocess.check_output(["bsdtar", "-xOf", path, "data.tar.*"])

        paths = subprocess.check_output(["bsdtar", "-tf", source], input=payload).decode().splitlines()

        def read(member):
            return subprocess.check_output(["bsdtar", "-xOf", source, member], input=payload)

    members = {}
    for raw in paths:
        name = raw.replace("\\", "/").removeprefix("./")
        require("release-notes" not in name.lower().split("/"), f"Unexpected release notes: {name}")
        require(name not in members, f"Duplicate archive entry: {name}")
        members[name] = raw

    def extract(name):
        require(name in members, f"Missing file: {name}")
        return read(members[name])

    return members, extract


def check_executable(data, kind, version, commit):
    if kind == "windows":
        pe = int.from_bytes(data[60:64], "little")
        require(data.startswith(b"MZ") and data[pe:pe + 6] == b"PE\0\0\x64\x86",
                "Expected a Windows AMD64 executable")
    elif kind in ("x86_64", "arm64"):
        cpu = b"\x07" if kind == "x86_64" else b"\x0c"
        require(data.startswith(b"\xcf\xfa\xed\xfe" + cpu + b"\0\0\x01"),
                f"Expected a {kind} Mach-O executable")
    else:
        require(data.startswith(b"\x7fELF\x02\x01") and data[18:20] == b"\x3e\0",
                "Expected a Linux x86_64 executable")
    require(b"\0" + version.encode() + b"\0" in data, f"Missing application version {version}")
    url = f"https://github.com/iMiKED/apk-icon-editor/commit/{commit}"
    require(url.encode() in data, f"Missing About link to commit {commit}")


def check_package(path, kind, version, commit, history, translations):
    names, read = archive(path, kind, version)
    if kind == "windows":
        binary = APP + ".exe"
        resources = ""
        require("imageformats/qwebp.dll" in names, "Missing Windows WebP plugin")
        require("Qt6Svg.dll" in names, "Missing Windows Qt SVG library")
    elif kind in ("x86_64", "arm64"):
        root = f"{TITLE}/" if path.suffix == ".dmg" else ""
        contents = f"{root}{TITLE}.app/Contents/"
        resources = contents + "MacOS/"
        binary = resources + APP
        check_plist(read(contents + "Info.plist"), version)
        require(contents + "PlugIns/imageformats/libqwebp.dylib" in names, "Missing macOS WebP plugin")
        require(any(name.startswith(contents + "Frameworks/QtSvg.framework/") and name.endswith("/QtSvg")
                    for name in names), "Missing macOS Qt SVG framework")
    else:
        root = "linux" if kind == "linux" else "usr"
        binary = f"{root}/bin/{APP}"
        resources = f"{root}/share/{APP}/"

    check_executable(read(binary), kind, version, commit)
    actual = read(resources + "versions.txt").decode("utf-8").replace("\r\n", "\n")
    require(actual == history, "versions.txt differs from deploy/general/versions.txt")
    for item in ["apktool.jar", "signer/apksigner.jar", *translations]:
        require(resources + item in names, f"Missing file: {resources}{item}")


def stage_packages(directory, output, version, commit, history, translations):
    expected = package_names(version)
    packages = collect_packages(directory, expected)
    for name, path in packages.items():
        print(f"Checking {name}", flush=True)
        check_package(path, expected[name], version, commit, history, translations)

    # A new directory prevents leftover packages or an old manifest from being published.
    output.mkdir()
    lines = []
    for name in sorted(packages):
        staged = shutil.copyfile(packages[name], output / name)
        with staged.open("rb") as stream:
            digest = hashlib.file_digest(stream, "sha256").hexdigest()
        lines.append(f"{digest}  {name}\n")
    (output / "SHA256SUMS").write_bytes("".join(lines).encode("ascii"))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("version", help="Application version, e.g. 3.0.3")
    parser.add_argument("--tag", help="Check the exact Git tag, e.g. v3.0.3")
    parser.add_argument("--packages", type=Path, help="Downloaded build artifacts to check")
    parser.add_argument("--output", type=Path, help="New directory for packages and SHA256SUMS")
    args = parser.parse_args()
    if bool(args.packages) != bool(args.output):
        parser.error("--packages and --output must be used together")

    history = check_sources(ROOT, args.version, args.tag)
    print(f"Release inputs match v{args.version}")
    if args.packages:
        commit = subprocess.check_output(["git", "rev-parse", "--short", "HEAD"], cwd=ROOT, text=True).strip()
        translations = [f"lang/{path.name}" for path in (ROOT / "deploy/general/lang").glob("apk-icon-editor.*.qm")]
        require(translations, "No translation catalogs found")
        stage_packages(args.packages, args.output, args.version, commit, history, translations)
        print(f"Verified release files: {args.output}")


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError, subprocess.CalledProcessError, plistlib.InvalidFileException) as error:
        sys.exit(f"Release check failed: {error}")

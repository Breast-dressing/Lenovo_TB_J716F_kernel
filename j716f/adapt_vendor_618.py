#!/usr/bin/env python3
"""Adapt the stock J716F Android vendor image to the mainline 6.18 kernel paths.

The mainline kernel exposes the SM8250 SoC bus as ``soc@0`` (see
Documentation/ABI/testing/sysfs-devices-platform-soc-ipa and the
``soc: soc@0`` node in sm8250.dtsi).  The stock Android 4.19 vendor image
hardcodes the older ``soc``/``soc.0`` paths in its fstab, init scripts,
ueventd rules and SELinux path patterns.  This script makes a copy of the
stock vendor image and rewrites only those text files; it never changes the
kernel or DTS and never modifies the input image.

The boot ramdisk's first-stage init gets its ``androidboot.boot_devices``
value from the boot header cmdline (see repack_boot_618.py), so that part of
the userspace adaptation lives in the boot image.  This script handles the
second-stage vendor userspace.

QCOM-specific binaries (for example libsdmcore.so and the USB HAL) contain
additional embedded legacy paths and depend on vendor kernel ABIs that do not
exist in mainline; they are reported but deliberately not binary-patched here.

Usage:
    adapt_vendor_618.py <stock_vendor.img> <output_vendor.img> [--force]
"""
import argparse
import hashlib
import os
import re
import shutil
import subprocess
import sys
import tempfile


TARGETS = (
    "/etc/fstab.qcom",
    "/etc/init/hw/init.target.rc",
    "/bin/init.qcom.early_boot.sh",
    "/bin/init.qcom.post_boot.sh",
    "/bin/init.qcom.sh",
    "/bin/init.qti.media.sh",
    "/etc/ueventd.rc",
    "/etc/mmigroup/factoryInterfaceConfig.json",
    "/etc/selinux/vendor_file_contexts",
    "/etc/selinux/vendor_sepolicy.cil",
)

# Replace the old kernel's soc paths with the mainline sysfs names.  Keep
# /sys/bus/platform/devices/... alone: those are bus device names, which do
# not contain the parent soc@0 directory.
REPLACEMENTS = (
    (b"/sys/devices/platform/soc/", b"/sys/devices/platform/soc@0/"),
    (b"/sys/devices/platform/soc.0/", b"/sys/devices/platform/soc@0/"),
    (b"/sys/devices/soc/", b"/sys/devices/platform/soc@0/"),
    (b"/sys/devices/soc.0/", b"/sys/devices/platform/soc@0/"),
    (b"/devices/platform/soc/", b"/devices/platform/soc@0/"),
    (b"/devices/soc/", b"/devices/platform/soc@0/"),
)

# Reported for visibility.  These are ELF binaries and vendor modules tied to
# QCOM vendor kernel ABIs; they are not text-edited by this script.
BINARY_USERS = (
    "/bin/hw/android.hardware.usb@1.2-service-qti",
    "/bin/spdaemon",
    "/bin/thermal-engine",
    "/lib/hw/vendor.lenovo.hardware.display@1.0-impl.so",
    "/lib64/hw/vendor.lenovo.hardware.display@1.0-impl.so",
    "/lib/libsdmcore.so",
    "/lib64/libsdmcore.so",
    "/lib/libboot_control_qti.so",
    "/lib64/libboot_control_qti.so",
)


def debugfs_path():
    path = shutil.which("debugfs")
    if not path:
        sys.exit("debugfs (e2fsprogs) is required")
    return path


def run_debugfs(image, command, *, write=False, check=True):
    args = [debugfs_path()]
    if write:
        args.append("-w")
    args += ["-R", command, image]
    result = subprocess.run(args, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
    if check and result.returncode != 0:
        sys.exit("debugfs failed (%s): %s"
                 % (command, result.stderr.decode(errors="replace").strip()))
    return result


def dump_file(image, image_path, host_path):
    run_debugfs(image, "dump %s %s" % (image_path, host_path))
    if not os.path.exists(host_path):
        sys.exit("debugfs could not dump %s" % image_path)
    return open(host_path, "rb").read()


def file_metadata(image, image_path, xattr_path):
    stat = run_debugfs(image, "stat %s" % image_path).stdout.decode(errors="replace")
    mode_match = re.search(r"Mode:\s+([0-7]+)", stat)
    user_match = re.search(r"User:\s+(\d+)", stat)
    group_match = re.search(r"Group:\s+(\d+)", stat)
    if not (mode_match and user_match and group_match):
        sys.exit("cannot parse debugfs stat for %s" % image_path)
    mode = 0o100000 | int(mode_match.group(1), 8)
    uid = int(user_match.group(1))
    gid = int(group_match.group(1))

    attributes = run_debugfs(image, "ea_list %s" % image_path).stdout.decode(errors="replace")
    names = re.findall(r"^\s{2}(\S+)\s+\(", attributes, re.MULTILINE)
    if names != ["security.selinux"]:
        sys.exit("%s has unsupported xattrs: %r" % (image_path, names))
    xattr_result = run_debugfs(
        image,
        "ea_get -f %s %s security.selinux" % (xattr_path, image_path),
    )
    if not os.path.exists(xattr_path):
        sys.exit("cannot read security.selinux from %s" % image_path)
    return mode, uid, gid


def replace_paths(data):
    counts = []
    result = data
    for old, new in REPLACEMENTS:
        counts.append((old, new, result.count(old)))
        result = result.replace(old, new)
    return counts, result


def sha256(path):
    digest = hashlib.sha256()
    with open(path, "rb") as handle:
        for chunk in iter(lambda: handle.read(4 * 1024 * 1024), b""):
            digest.update(chunk)
    return digest.hexdigest()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("stock_vendor", help="stock vendor.img (read only)")
    parser.add_argument("output_vendor", help="new adapted vendor.img")
    parser.add_argument("--force", action="store_true",
                        help="replace an existing output image")
    args = parser.parse_args()

    stock = os.path.abspath(args.stock_vendor)
    output = os.path.abspath(args.output_vendor)
    if stock == output:
        sys.exit("input and output must be different; the stock image is never modified")
    if not os.path.isfile(stock):
        sys.exit("missing stock vendor image: %s" % stock)
    if os.path.exists(output) and not args.force:
        sys.exit("output exists (use --force to overwrite): %s" % output)

    os.makedirs(os.path.dirname(output) or ".", exist_ok=True)
    shutil.copy2(stock, output)
    if os.path.getsize(stock) != os.path.getsize(output):
        sys.exit("vendor image copy size mismatch")

    with tempfile.TemporaryDirectory(prefix="j716f-vendor-") as temporary:
        commands = []
        expected = {}
        for index, image_path in enumerate(TARGETS):
            host_old = os.path.join(temporary, "old-%d" % index)
            old_data = dump_file(output, image_path, host_old)
            mode, uid, gid = file_metadata(
                output, image_path, os.path.join(temporary, "xattr-%d" % index)
            )
            counts, new_data = replace_paths(old_data)
            if new_data == old_data:
                print("%s: no legacy paths, skipped" % image_path)
                continue
            host_new = os.path.join(temporary, "new-%d" % index)
            with open(host_new, "wb") as handle:
                handle.write(new_data)
            xattr_copy = os.path.join(temporary, "keep-%d" % index)
            shutil.copyfile(os.path.join(temporary, "xattr-%d" % index), xattr_copy)

            expected[image_path] = (new_data, mode, uid, gid, xattr_copy)
            commands += [
                "rm %s" % image_path,
                "write %s %s" % (host_new, image_path),
                "set_inode_field %s mode %s" % (image_path, "0%o" % mode),
                "set_inode_field %s uid %d" % (image_path, uid),
                "set_inode_field %s gid %d" % (image_path, gid),
                "ea_set -f %s %s security.selinux" % (xattr_copy, image_path),
            ]
            changed = ["%s -> %s (%d)"
                       % (old.decode(), new.decode(), count)
                       for old, new, count in counts if count]
            print("%s: %s, %d -> %d bytes"
                  % (image_path, ", ".join(changed), len(old_data), len(new_data)))

        if not commands:
            sys.exit("no vendor text files needed path adaptation")

        command_file = os.path.join(temporary, "patch.debugfs")
        with open(command_file, "w") as handle:
            handle.write("\n".join(commands) + "\n")
        result = subprocess.run(
            [debugfs_path(), "-w", "-f", command_file, output],
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
        )
        if result.returncode != 0:
            sys.exit("debugfs patch batch failed: %s"
                     % result.stderr.decode(errors="replace").strip())

        # Verify content, mode, ownership and the exact SELinux label.
        for image_path, (new_data, mode, uid, gid, xattr_copy) in expected.items():
            index = TARGETS.index(image_path)
            host_check = os.path.join(temporary, "check-%d" % index)
            got = dump_file(output, image_path, host_check)
            if got != new_data:
                sys.exit("%s content verification failed" % image_path)
            got_mode, got_uid, got_gid = file_metadata(
                output, image_path, os.path.join(temporary, "check-xattr-%d" % index)
            )
            if (got_mode, got_uid, got_gid) != (mode, uid, gid):
                sys.exit("%s metadata verification failed" % image_path)
            got_xattr = open(os.path.join(temporary, "check-xattr-%d" % index), "rb").read()
            wanted_xattr = open(xattr_copy, "rb").read()
            if got_xattr != wanted_xattr:
                sys.exit("%s SELinux label verification failed" % image_path)

    print("")
    print("stock  : %s (%d bytes, sha256 %s)"
          % (stock, os.path.getsize(stock), sha256(stock)))
    print("adapted: %s (%d bytes, sha256 %s)"
          % (output, os.path.getsize(output), sha256(output)))
    print("")
    print("Binary users still carrying old QCOM paths (NOT text-patched):")
    for path in BINARY_USERS:
        print("  " + path)
    print("4.19 kernel modules in /lib/modules are likewise left in place; the "
          "6.18 kernel will not load them.  Mainline modules/HAL replacement is "
          "a separate adaptation step.")


if __name__ == "__main__":
    main()

# ISO layer

## Purpose

Builds NEXUS OS images from a fixed point in time of the Ubuntu archive.

## Architecture

| Path | Content |
| --- | --- |
| `build.sh` | Runs one build stage |
| `config/release.conf` | Ubuntu release, CPU architecture and archive snapshot |
| `config/packages-base.txt` | Packages in the base root filesystem |
| `hooks/`, `includes/`, `scripts/` | Empty until Phase 2 |

| Stage | Result | Status |
| --- | --- | --- |
| `rootfs` | `.tar` root filesystem, package manifest and checksums | Working |
| `image` | Bootable ISO | Phase 2. The script exits with code 6 |

The reasoning is in [decision 0003](../docs/decisions/0003-iso-build.md).

## Dependencies

[`tools/packages/iso.txt`](../tools/packages/iso.txt), root rights in a
container, and access to `https://snapshot.ubuntu.com`.

## Build and test

```sh
tools/build-iso.sh --check
tools/build-iso.sh
tools/container.sh --iso tests/iso/reproducible-rootfs.sh
```

Results go to `iso/output`, which Git ignores.

The test builds twice, on two simulated hosts that differ in host name, DNS
settings, umask, time zone, locale, home directory, `TMPDIR` and output path.
It fails if the archives differ or contain a value from either host.

The image has no `/etc/hostname` and no `/etc/resolv.conf`, and its
`/etc/machine-id` is empty. Each installed or live system has to get its own.

## Known limitations

- The root filesystem has no kernel, boot loader or desktop. It cannot boot.
- The test runs on one machine, so both builds share the kernel, clock, CPU
  and container image. Identical archives from two different machines are not
  confirmed yet. Compare the checksum with the one in the CI log.
- Files in `iso/output` belong to root, because the container runs as root.

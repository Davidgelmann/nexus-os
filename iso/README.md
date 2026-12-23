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

## Known limitations

- The root filesystem has no kernel, boot loader or desktop. It cannot boot.
- Reproducibility is tested on one machine with two builds, not across
  different hosts.
- Files in `iso/output` belong to root, because the container runs as root.

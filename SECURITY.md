# Security

## Reporting a problem

Do not describe an unfixed vulnerability in a public issue. Use **Security >
Report a vulnerability** on the GitHub repository. If that button is missing,
open an issue that only asks for a private contact.

NEXUS OS has no release yet, so no version receives security updates.

## Rules for the code

- The desktop never runs as root.
- Privileged work goes through a small D-Bus service with a polkit action.
- Input from files, D-Bus and the network is validated before use.
- Scripts pass arguments as arrays and never build shell commands from input.
- No credentials or private keys in the repository, images or logs.
- AppArmor, package signature checks and Secure Boot support stay enabled.
- Nothing partitions, formats or overwrites a disk without a person confirming.

## Live image

- The live user has an empty password, `sudo` without a password and no automatic
  screen lock. Anyone at the keyboard has full control. These settings are made
  at boot, not stored in the image.
- With Secure Boot, `shim`, GRUB and the kernel are checked. The boot menu,
  initramfs and root filesystem are not signed.
- The image contains no private keys. Certificates are created at boot.
  `tests/iso/reproducible-image.sh` searches for keys.
- The image contains no test code. The boot test passes its collector through the
  virtual machine's firmware tables.

## Supply chain

- Image packages come from the signed Ubuntu archive at a pinned snapshot, and
  APT checks the signatures.
- The NEXUS packages are not signed. The image build takes them from a temporary
  local folder that APT is told to trust. The image keeps no such source.
- `iso/build.sh --cache` trusts the files in the cache folder, because APT
  compares only their size. Nobody else may be able to write to it.
- CI actions are pinned to a full commit hash and get read-only access.
- The development container uses the moving `ubuntu:26.04` tag and current
  packages. It is not copied into an image, but its tools build the
  images and compile `nexus-shell`, so a compromised container could change the
  result.
- `tools/container.sh --iso` runs as root in the container, with the
  `SYS_ADMIN` capability and without AppArmor confinement, because
  `mmdebstrap` needs to mount file systems. Run only trusted code with it.

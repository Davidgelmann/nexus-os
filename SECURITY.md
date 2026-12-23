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

## Supply chain

- Image packages come from the signed Ubuntu archive at a pinned snapshot, and
  APT checks the signatures.
- CI actions are pinned to a full commit hash and get read-only access.
- The development container uses the moving `ubuntu:26.04` tag and current
  packages. It is not copied into an image, but its tools build the root
  filesystem, so a compromised container could change the result.
- `tools/container.sh --iso` runs as root in the container, with the
  `SYS_ADMIN` capability and without AppArmor confinement, because
  `mmdebstrap` needs to mount file systems. Run only trusted code with it.

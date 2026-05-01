# DSand

A lightweight C wrapper for `bwrap` (Bubblewrap) to run Linux processes in secure, isolated sandboxes. 
By default, DSand mounts system directories (`/usr`, `/bin`, `/lib`, `/etc`) as read-only, isolates `/dev` and `/tmp`, and unshares the PID namespace.

## Dependencies

*   **Arch Linux:** `sudo pacman -S bubblewrap gcc`
*   **Debian/Ubuntu:** `sudo apt install bubblewrap gcc`

## Build
```bash
gcc -O2 dsand.c -o dsand
```

## Usage

```bash
./dsand [-n] [-H] [-c] [-b <path>] -e <binary> [args...]
```

### Options

*   `-n`, `--no-net`: Disables network access (loopback only).
*   `-H`, `--no-home`: Hides the real `$HOME` directory by mounting an empty `tmpfs` over it. Without this flag, `$HOME` is mounted as read-only.
*   `-c`, `--clean-env`: Clears all host environment variables except `TERM` to prevent token/key leaks.
*   `-b`, `--bind <path>`: Mounts the specified directory with read and write permissions inside the sandbox. Can be used multiple times.
*   `-e`, `--exec <binary>`: **Required.** Specifies the absolute path to the target executable. Must be the last option before the target's arguments.

## Examples

**1. Isolated shell (no network, hidden home, clean environment):**
```bash
./dsand -n -H -c -e /bin/bash
```

**2. Python script with write access to a specific folder only:**
```bash
./dsand -n -H -c -b /tmp/project -e /usr/bin/python3 /tmp/project/script.py
```

**3. Read-only system test (will fail to create a file):**
```bash
./dsand -e /bin/touch /etc/test_file
```
# UART application update protocol 1

The transport is 115200 8N1 without RTS/CTS or XON/XOFF. Multi-byte fields use
little-endian encoding. Both endpoints use `shared/update_protocol.h` and the
same CRC32 and SHA256 implementations. This is a wired maintenance protocol.

| Byte | Size | Meaning |
|---|---|---|
| 0 | 4 | ASCII `NUA1` |
| 4 | 1 | Operation; replies use request operation OR `0x80` |
| 5 | 1 | Request zero; response status |
| 6 | 2 | Payload length, 0..1024 |
| 8 | 4 | Sequence number echoed by the receiver |
| 12 | 4 | Request file offset; response accepted file offset |
| 16 | 4 | CRC32 over header bytes 0..15, followed by payload |
| 20 | 0..1024 | Payload |

CRC32 uses the reflected IEEE polynomial `0xedb88320`, initial and final
complement. The `123456789` check value is `0xcbf43926`.

| Operation | ID | Request | Completion |
|---|---|---|---|
| HELLO/query | 1 | Empty | Protocol, ELF class/machine, active/previous SHA256, maximum size |
| BEGIN | 2 | File size uint32 + 32-byte SHA256 | Owned staging file and recovery journal created |
| DATA | 3 | 1..1024 bytes, exact expected offset | Full chunk stored; next accepted offset returned |
| COMMIT | 4 | Empty, offset equals file size | Hash/ELF validated, file synced, active state replaced and directory synced |
| ABORT | 5 | Empty | Uncommitted transfer discarded; active version retained |
| ROLLBACK | 6 | Empty | Previous verified version selected; effective at next launch |

Statuses: 0 success, 1 bad request, 2 I/O/free-space failure, 3 hash/ELF verification
failure, 4 state/offset/previous-version failure. Invalid CRC packets receive no
reply. Oversized payloads are rejected. File size is 52 bytes through 8 MiB;
available storage must also accommodate the incoming file.

The receiver accepts one selected application name, `m032_rgb_usb`. The wire
protocol carries neither a destination path nor shell commands. ELF class,
little-endian encoding and machine must match the running Linux receiver.
Matching these fields does not establish C-library/loader compatibility; product
builds use the corresponding toolchain and rootfs.

## State and recovery

- A BEGIN/DATA transfer changes staging storage, leaving the active application intact.
- SHA256-addressed release directories contain the verified ELF. A single atomic
  `active` manifest holds both the current and previous hash.
- A checksummed journal binds a temporary name to its inode/device/size. Startup
  recovery under an exclusive lock discards that identified incomplete transfer.
  An invalid journal is preserved for manual diagnosis rather than guessed cleanup.
- File data, release directories and active-state directory entries are synced.
  A filesystem or power-loss guarantee still depends on the actual storage stack.
- After successful activation, cleanup keeps current/previous versions and preserves
  unrecognized files. Existing running processes retain the old inode until they exit.
- A 15-second idle timeout discards an unfinished receive session. The GUI issues
  ABORT on pre-commit cancellation where communication is available.
- COMMIT or ROLLBACK may have taken effect even if the reply is lost. The GUI does
  not blindly resend either operation. Query the active SHA256 to reconcile it.
- Uploading a file whose hash is already active is a no-op in the PC client.

CRC32/SHA256 detect transfer corruption; they do not authenticate the sender.
This service assumes a trusted physical UART maintenance connection and does not
provide signed packages, dependency installation or automatic process restarts.

Directory synchronization semantics follow [Linux fsync](https://man7.org/linux/man-pages/man2/fsync.2.html).
Serial configuration uses the [Win32 communications API](https://learn.microsoft.com/en-us/windows/win32/devio/configuring-a-communications-resource).

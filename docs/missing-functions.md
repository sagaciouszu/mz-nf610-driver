# Missing-function inventory vs linux-minidisc libnetmd

The reference public headers (libnetmd.h, playercontrol.h, netmd_dev.h,
libnetmd_extended.h, secure.h) and the implementations in
linux-minidisc/libnetmd are the source of truth for this inventory.
"Ours" means libnetmd-core (userspace) unless a row says otherwise.
Kernel sysfs coverage is listed separately at the end.

## Implemented (original suite)

Device: init/list/open/close equivalents (netmd_init, netmd_open,
netmd_close, netmd_get_devname via info strings).
Player: play, pause, stop, next, prev, restart, goto track
(netmd_set_track), get_track, get_position.
Titles: get_disc_title (netmd_request_title), get_track_title, track count
(parsed from the disc header token).

## Tranche 1 (hardware-verified on a blank MZ-NF610 disc)

| Reference function | Ours | Notes |
|---|---|---|
| netmd_delete_track | netmd_delete_track, netmd_wipe_disc, CLI delete-track / wipe --yes | Frame verified by wiping a 33-track disc to empty |
| netmd_fast_forward / netmd_rewind | netmd_fast_forward / netmd_rewind, CLI ff / rew | Playback codes 0x39 / 0x49 |
| netmd_set_playmode | netmd_set_playmode, CLI playmode | Mode word at frame offset 10 |
| netmd_move_track | netmd_move_track, CLI move-track | Words at offsets 9 and 14 |
| netmd_cache_toc / netmd_sync_toc | netmd_cache_toc / netmd_sync_toc, CLI cache-toc / sync-toc | Differ at offset 6 |
| netmd_get_disc_capacity | netmd_get_disc_capacity, CLI capacity | Times at reply offsets 27/34/41; on a blank disc "recorded" reads 0:04:30 (the reference field label for recorded time; we do not know what it counts on a blank disc) |
| netmd_request_track_time | netmd_get_track_time, CLI track-time | Minute/second/tenth BCD at reply offsets 28/29/30 |

## Tranche 2 (implemented)

Rename (netmd_set_track_title via CLI rename-track, netmd_set_disc_title via
rename-disc; kernel disc_title/track_title are now RW), seek-to-time
(netmd_set_time, CLI goto-time, kernel goto_time), track bitrate/flags
queries (trackinformation.c), and the disc-header model
(netmd_parse_disc_info / netmd_serialize_disc_info plus group
create/delete/rename/put/move on the model; device-level via
netmd_get_disc_info/netmd_write_disc_info and CLI disc-info/group-*).
Title and group write/read round-trips verified on the blank disc.
Track-title writing shares the verified frame format; a write-then-readback
on a real track is still untested. Kernel tranche-1 mirrors
(ff/rew/cache-toc/sync-toc tokens, delete_track, move_track, playmode,
capacity, track_time) are also implemented and hardware-verified.

(Original tranche-2 plan follows for reference.)

| Reference function | Planned API | Notes |
|---|---|---|
| netmd_set_title | netmd_set_track_title | Frame 0x07 0x02...; needs current title first to fill the old-size field (offset 20), new size at offset 16 |
| netmd_set_disc_title | netmd_set_disc_title | Same frame family for the disc title |
| netmd_set_time | netmd_goto_time | Frame 0x50... with BCD track + hour/min/sec/frame; needs proper_to_bcd encoder |
| Disc-header model: netmd_initialize_disc_info, netmd_parse_disc_title, netmd_parse_group, netmd_parse_trackinformation, netmd_write_disc_header | Pure parsing/manipulation of the disc-title header string; transport via set_disc_title | Client-side data model; testable without hardware except the write-back |
| netmd_create_group, netmd_set_group_title, netmd_put_track_in_group, netmd_move_group, netmd_delete_group | Built on the disc-header model | Same write-back path |
| netmd_clean_disc_info | n/a | Frees the reference's malloc'd model; our value-type API has nothing to free |

## Not planned (documented exclusions)

| Reference area | Why excluded |
|---|---|
| secure download (netmd_secure_recv_track) | Implemented per reference protocol (session, setup-download, cmd 0x30, bulk receive on EP 0x81, accepted handshake; CLI download). The MZ-NF610 firmware answers cmd 0x30 with NOT_IMPLEMENTED (0x08) in every session variant, while sibling secure commands (0x23 get UUID) work in the same session: checkout is not implemented on this model. Code retained for models that support it. |
| netmd_secure_delete_track (signature-based) | Deletes protected tracks using a device signature; plain delete-track covers unprotected tracks |
| libnetmd_extended.h response-parsing helpers (netmd_check_response_bulk, netmd_read_word, ...) | Internal helpers for the secure bulk protocol, not device operations |

## Upload (implemented)

Recording works via the secure session in libnetmd/secure.c, reimplemented
in netmd_secure.c plus the session sequence in netmd_core.c:
leave/enter session, track-protection mode, EKB send-key-data (constants
from the reference client), retailmac session-key derivation, setup
download, DES-CBC packet preparation (first packet carries total length,
encrypted packet key, and IV; per-packet IV chaining from the last
plaintext block), bulk transfer on endpoint 0x02, interim/accepted
handshake, TOC cache, title set, TOC sync, secure commit, key forget.
Input is WAV: 44.1kHz 16-bit PCM (stereo/mono, byte-swapped internally)
or pre-encoded ATRAC3 WAV (LP2/LP4 pass-through). Hardware-verified by
recording PCM tracks to a blank MZ-NF610 disc and playing them back.
Note: the poll pacing in both transports now sleeps 1s between
not-ready polls (as the reference does); without it, post-transfer
replies are missed because the device answers polls immediately.

The older netmd_write_track (OMG-file transfer in libnetmd.c) remains
unimplemented; the secure recorder supersedes it for WAV input.

## Kernel sysfs mirror gaps

Closed by the mirror tranches: ff/rew/cache-toc/sync-toc control tokens,
delete_track, move_track, playmode, capacity, track_time, disc_title and
track_title read/write, and goto_time. Remaining kernel-side gap: the
group operations (disc-header model) exist only in userspace; the raw
module already exposes every operation at the transport level.

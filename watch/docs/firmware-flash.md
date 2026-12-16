# Padel Watch Remote — firmware flash and recovery

How to flash a CI-built firmware artifact onto the Waveshare ESP32-S3-Touch-AMOLED-2.06 and how to recover. **Host-only document: no step here has been run on a physical watch. Flash, boot, display, touch, PMIC and NVS on hardware are NOT RUN** (lab checklist: [simulator-setup.md](simulator-setup.md) §5, pins: [toolchain-handoff.md](toolchain-handoff.md)).

Rules that never change:

- **Never erase the whole flash chip** on a watch, with any tool or option. It destroys the factory image, the PHY calibration data and the BLE bonds, and nothing in this project needs it.
- **Never program eFuses.**
- The only erase this project allows is the settings partition `padelcfg`, by hand, described in [Reset settings only](#reset-settings-only).
- Keep the factory backup private. Never commit, publish or attach it: it can hold device-unique data.

## Prerequisites

- A data-capable USB cable, and the watch powered (charged) before flashing.
- Python 3.13 and `esptool` (`python -m pip install esptool`; ESP-IDF's own environment also has it). Use the same major version as the pinned ESP-IDF v5.5.5 where you can.
- The firmware artifact `padel-watch-fw-v<version>-<sha>` from the CI run (**Actions → run → Artifacts**, kept 30 days), or a source build from `watch/tools/firmware/build.sh`.

## 1. Check the artifact

```sh
cd padel-watch-fw-v<version>-<sha>
shasum -a 256 -c SHA256SUMS      # every line must say OK (sha256sum -c on Linux)
cat build-info.json
```

In `build-info.json` confirm:

- `version` and `git_head_sha` are the commit you mean to flash (`git_head_sha` is the PR head on pull-request builds; `git_sha` is then CI's synthetic merge commit, so do not look for it on the branch);
- `chip` is `esp32s3` and `flash_size` is `32MB`;
- `flash_offsets` is exactly `0x0` bootloader, `0x8000` partition table, `0x20000` app;
- `settings_partition` (`padelcfg`, offset `0x10000`, size `0x6000`) — you need it for a settings-only reset;
- `hardware_validation` is `NOT RUN`.

Stop if a checksum fails or a value differs. Do not flash a partially downloaded artifact.

## 2. Connect and find the port

1. Put the watch in download mode: hold **BOOT**, tap **RST** (or plug USB in while holding BOOT), release BOOT. Confirm the exact sequence for your PCB revision in the [Waveshare documentation](https://docs.waveshare.com/ESP32-S3-Touch-AMOLED-2.06).
2. Find the port: `ls /dev/cu.usbmodem*` on macOS, `ls /dev/ttyACM* /dev/ttyUSB*` on Linux (serial permission: `dialout` group). Pick it by unplugging and replugging the cable, never by guessing.
3. Check you are talking to the right chip:

   ```sh
   python -m esptool --chip esp32s3 -p <port> chip-id
   python -m esptool --chip esp32s3 -p <port> flash-id    # expect 32 MB flash
   ```

## 3. Back up the factory image first

Before the first flash of a watch, read the whole flash (32 MB, a few minutes):

```sh
python -m esptool --chip esp32s3 -p <port> -b 460800 read_flash 0 0x2000000 factory-backup.bin
shasum -a 256 factory-backup.bin > factory-backup.bin.sha256
```

Store it outside the repo. This is the way back to the vendor firmware. Reading is non-destructive.

## 4. Flash

From inside the artifact directory:

```sh
python -m esptool --chip esp32s3 -p <port> -b 460800 write_flash @flash_args
```

`flash_args` carries the mode, frequency, size and the three images:

| Offset    | File                                  |
| --------- | ------------------------------------- |
| `0x0`     | `bootloader/bootloader.bin`           |
| `0x8000`  | `partition_table/partition-table.bin` |
| `0x20000` | `padel_watch.bin`                     |

From a source build instead, in an ESP-IDF v5.5.5 shell: `idf.py -C watch/targets/firmware -B <build-dir> -p <port> flash`. Both paths write only these three regions. The default `nvs` partition, `phy_init` and `padelcfg` are left alone, so stored settings survive a reflash.

Then reset the watch (tap RST, or unplug and replug without BOOT).

## 5. Watch the serial output

```sh
python -m serial.tools.miniterm <port> 115200      # or: idf.py -p <port> monitor
```

The firmware is disarmed after every boot. Fault codes it prints, and what the screen does:

| Code      | Meaning                                              | Result                                                                                                    |
| --------- | ---------------------------------------------------- | --------------------------------------------------------------------------------------------------------- |
| `E-LCD01` | Display or LVGL init failed                          | No UI. The watch stays disarmed with serial alive; reflash or restore.                                    |
| `E-LCD02` | A panel power or brightness call failed              | Latched: `hwfail` screen with the code, disarmed, cannot re-arm. Retry restarts.                          |
| `E-TP01`  | Touch init failed                                    | `hwfail` screen with the code, disarmed. Retry restarts the watch.                                        |
| `E-PM01`  | PMIC probe failed or no battery                      | Boots normally; battery shows `—`.                                                                        |
| `E-NV01`  | `padelcfg` was invalid and was erased once           | Settings return to defaults. Nothing else is erased.                                                      |
| `E-NV01`  | Storage open failed even after that erase (degraded) | Boots with defaults, nothing is loaded, every save fails (toast). Fix: reflash, or erase only `padelcfg`. |
| `E-HID01` | Known-host reconnect gave up after 1, 2, 4, 8 s      | `lost` screen, disarmed. Retry starts the bounded reconnect again; nothing is resent.                     |
| `E-HID02` | BLE stack or HID service did not start               | Startup-failure screen with the code. Retry restarts the watch. No bond is erased.                        |

## Bluetooth pairing and bonds

The watch is a BLE HID keyboard named `Padel Remote-XXXX` (the last two bytes of its own address). It sends the four HID v2 key reports and a neutral release, and nothing else.

- **Pairing** happens only inside the explicit pairing window (default 120 s) opened from the pair screen. Only then does the watch advertise as discoverable and accept a pairing request. After the window closes, is cancelled, or fails, it stops advertising and refuses new pairing.
- **Security: Just Works.** The watch has no passkey or numeric-comparison screen, so the link uses LE Secure Connections with bonding and IO capability none (Just Works). **First pairing has no man-in-the-middle protection.** The only control is the short, explicit window: pair in a place you trust, and do not leave the window open. This is a documented limitation, not a silent downgrade (ARCHITECTURE §6.2).
- **Reconnect** uses non-discoverable, connectable advertising for the bonded host only. It retries after 1, 2, 4 and 8 s, then gives up (`E-HID01`) until you press Retry. A central that is identified as another host, or that connects and does not finish encrypting and subscribing within 5 s, is disconnected and counted as a failed attempt (it never becomes a link and cannot hold the radio); an unknown host's bond is removed. A new bond is never accepted outside the window, and a bond the stack stored for a pairing that never became usable (window ended, cancelled or dropped before the host subscribed) is removed again.
- **One host at a time.** To pair another iPad, forget the host on the watch (with confirmation) and also remove "Padel Remote-XXXX" in the iPad's Bluetooth settings.
- **Forget** removes that one bond from the BLE stack. Language, brightness and timeouts in `padelcfg` are untouched, and nothing is erased from flash.
- **Where bonds live.** The BLE stack keeps its keys in the default `nvs` partition; preferences live in `padelcfg`. A bond store the stack cannot open is reported as `E-HID02` and is never erased automatically. The serial log never prints an address, key or passkey.
- After every (re)connection the watch sends a neutral release before the link counts as ready, and a lost link never queues or resends a report or re-arms the watch.

None of this has run on a watch or an iPad: pairing, reconnect, report delivery and RF behaviour are **NOT RUN** until the lab (slice 11).

## Recovery

Work from the least to the most invasive.

1. **Bad build or watch does not boot:** put the watch in download mode (§2) and reflash the same artifact, or a previous known-good one (§4). That rewrites bootloader, partition table and app and fixes any broken firmware.
2. **Want the vendor firmware back:** restore the backup from §3. This rewrites everything, including the partition table:

   ```sh
   python -m esptool --chip esp32s3 -p <port> -b 460800 write_flash 0 factory-backup.bin
   ```

3. **Port not found or flashing fails midway:** try another cable or port, hold BOOT while connecting, lower the speed (`-b 115200`), then retry §4. A failed write leaves the chip in ROM download mode, so it can always be flashed again.
4. **Download mode unreachable:** stop and check the Waveshare recovery notes for your PCB revision. Do not erase the flash or touch eFuses to "fix" it.

### Reset settings only

Preferences (language, brightness, timeouts) live only in the `padelcfg` partition. To reset them without touching anything else, read the offset and size from `build-info.json` (`settings_partition`) and erase just that region by hand:

```sh
python -m esptool --chip esp32s3 -p <port> erase_region 0x10000 0x6000
```

Do not script this, and do not widen the range. The firmware also resets `padelcfg` on its own (`E-NV01`) if it is unusable; an unreadable or corrupt record falls back to defaults without any erase.

## What this artifact does not prove

Boot, display, touch, wake from a dark panel, PMIC readings, NVS across a power cycle, BLE pairing, bonding, reconnect and report delivery to an iPad, firmware size/heap and render latency are verified only by compile and host tests. They stay **NOT RUN** until the lab checklist in [simulator-setup.md](simulator-setup.md) §5 records a physical result.

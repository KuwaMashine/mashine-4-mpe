# Install and restore Mashine 4 MPE 0.4.3

This firmware is for the **M-VAVE FM-1**. Extract the release archive on your computer. The firmware file is `mashine-4-mpe-0.4.3.fwsc`. The accompanying files are `Mashine 4 MPE - Player's manual.pdf`, `Install and restore.md`, `Release notes.md` and `Export a set.html`.

Use **M-Flasher** on Windows, macOS or Linux. Get it from the tool’s author and connect the FM-1 directly with a USB **data** cable. [M-Flasher downloads](https://github.com/jvitkauskas/m-flasher/releases) · [M-Flasher user guide](https://github.com/jvitkauskas/m-flasher/blob/main/docs/usage.md)

## Before restarting the instrument

1. **Save anything you have been editing.** On Mashine 4 MPE or LinnStrument Beatbox 0.4.1 and later, stop playback, tap **SAVE** on PLAYER, select an empty **U01–U16** slot and tap **SAVE** again. On Beatbox 0.4, tap **HOME**, tap **SEL** twice, choose USER with **ALGORITHM**, highlight an empty slot and tap **SAVE**. For earlier versions or other firmware, use the current firmware’s project save or editor backup to keep your working edits. A full flash backup captures what has already been written to the instrument.
2. Close any DAW or editor using the FM-1 MIDI port. Power on the FM-1, open M-Flasher and put the instrument into download mode using the route for its current firmware.

| Currently running | How to enter download mode |
| --- | --- |
| M-VAVE stock firmware | Connect the running FM-1. When M-Flasher recognises it over USB MIDI, click **DOWNLOAD MODE**. The M-Flasher guide documents this route for FM-1 stock 015. |
| Mashine 4 MPE, LinnStrument Beatbox, Clipper or a supported Felucca/SLOOP build | Stop playback and hold **OCT−** and **OCT+** together for at least five seconds. Wait for M-Flasher to reconnect in download mode. |
| Another firmware with m-bootloader already installed | Hold **REC** while switching the FM-1 on. For a different setup, follow the download-mode directions for your installed firmware. |

3. **Check the model in M-Flasher.** Proceed when the device panel identifies your connected unit as an **FM-1**. Choose **Back up the whole flash**. Open **Backups** in M-Flasher and keep the matching **1 MiB (1,048,576-byte) .bin and .json** together in a folder labelled with your unit and date. These two files are your route back to this firmware and its saved data. [M-Flasher backup and restore reference](https://github.com/jvitkauskas/m-flasher/blob/v0.12.1/docs/usage.md)

## Install in the browser

After the full backup, restart the FM-1 into its ordinary playing screen and close M-Flasher. Open the [Mashine web installer](https://kuwamashine.com/mashine-4-mpe/install/) in desktop Chrome or Edge, connect one FM-1 by USB and choose **Check connected FM-1**. Compare **Current firmware** with **Firmware to install**. A normal stock V15 replies with `FM-1_015`. Community firmware also supplies its running name and version.

Installing over stock V15 replaces the factory synth and may make its saved sounds inaccessible. Check that you have the full 1 MiB backup and matching JSON, tick the backup box, choose **Install Mashine 0.4.3**, then review and confirm. Keep USB and power connected until the FM-1 restarts and the page verifies **Mashine 4 MPE 0.4.3**. For V16, an unknown identity or unavailable Web MIDI, use M-Flasher below.

We tested this sequence in desktop Chrome on a physical FM-1. Cancelling the final prompt left V15 running. After we confirmed the install, the FM-1 restarted on 0.4.3 and a fresh version check disabled the Install button.

## Install with M-Flasher

1. In M-Flasher choose **Install firmware (.fwsc)**, then select `mashine-4-mpe-0.4.3.fwsc`. Check the model and proposed write in the preview. The firmware install uses the existing bootloader.
2. Confirm the installation and keep the USB cable connected and the FM-1 powered until M-Flasher finishes writing and verifying.
3. Restart the FM-1 after verification. You can use M-Flasher’s restart action if offered, or disconnect the USB cable and switch the instrument off and on. Look for **Mashine 4 MPE** and **0.4.3** on the startup screen, then the four-track PLAYER.
4. To hear a factory set, press **HOME**, tap the small **SEL** button twice, and turn **ALGORITHM left** for FACTORY. Turn the large **SELECT** dial to **F03 Sounding Line**, tap **SEL** and press **PLAY/STOP**.

## Restore the firmware you had before

Save any new music you want to keep before restoring. On Mashine 4 MPE, the included **Export a set.html** can copy individual saved U slots to your computer. Make a new full M-Flasher backup as well if you want to return to the entire current setup.

1. Put the FM-1 back into download mode and confirm the device model.
2. Choose **Restore a backup** and select the **full-device .bin** you made from this same FM-1 before installation. Keep its matching JSON beside it. A 3,840-byte set export belongs to one musical performance and cannot restore the device.
3. Review the proposed changes and confirm. The restore replaces the instrument’s current saved state with the chosen backup. Wait for verification, restart, then check the previous firmware and one of your saved sounds or performances.

## If something looks different

If the FM-1 never appears in M-Flasher, check the cable supports data, connect directly to the computer and close any MIDI editor using its port. Retry the download-mode route for the firmware currently running. If the model is unclear, save the app’s message and consult the [M-Flasher connection guide](https://github.com/jvitkauskas/m-flasher/blob/main/docs/usage.md#download-mode).

If the dials take larger or smaller steps after a restart, check **MENU → SCREEN → KNOB ACCEL**. We have seen this preference revert on one unit. Set it again to suit your playing.

# android_kernel_xiaomi_sm8350, `skyline-A17`

Linux **6.12.97** for the **Xiaomi 11T Pro** (`vili`, Snapdragon 888,
SM8350), as used by SkylineUI A17. The kernel reports itself as
`6.12.97-Skyline`.

The phone came with a 5.4 kernel and keeps its 5.4 vendor and firmware. This
is suvojeet-sengupta's `redwood-6.12-kernel`, Qualcomm's
`KERNEL.PLATFORM.5.0` with Google's `android16-6.12` merged in, moved onto
vili. [README.redwood.md](README.redwood.md) is its own description and also
says where each directory comes from.

The kernel has no root solution in it.

## State

Tried on one phone (global version, 8 GB) on top of SkylineUI A17:

- Display at 60 and 120 Hz, touch, GPU, video playback and recording
- Speakers, earpiece, microphones, the ultrasound proximity sensor, vibration
- Wi-Fi, Bluetooth calls and music, mobile data and calls
- Cameras, side fingerprint reader, sensors
- Charging with the 120 W charger, deep sleep, USB
- Encryption, screen lock and the data written by the 5.4 kernel

In the tree but not tried on the phone yet:

- NFC (`nxp-nci`), the infrared blaster (`ir-spi`) and Xiaomi's thermal nodes
  (`mi_thermal`)
- "Hey Google" (the 32-bit listen ioctls)
- The upstream and Qualcomm fixes picked on top of the base
- The final form of the Wi-Fi changes

The flash LED could not be tested: the one on the test phone is broken.

## What is where

| Path | What |
|---|---|
| `vili/` | How to build it, and the order the modules load in |
| `kernel_platform/qcom/opensource/devicetree/qcom/vili-overlay.dtso`, `vili/` | The device tree |
| `vendor/vili-modules` | vili's own modules: touch, fingerprint, video, CVP, Bluetooth power, the compatibility with the 5.4 vendor |
| `vendor/camera54` | The 5.4 camera driver on 6.12 |
| `vendor/audio-kernel` | Audio, with the Cirrus amplifiers and the ultrasound engines |
| `vendor/wlan` | Wi-Fi (QCA6490) |

## Building

See [vili/README.md](vili/README.md).

## Credits

- [suvojeet-sengupta](https://github.com/suvojeet-sengupta): the redwood
  6.12 kernel this is based on, the 5.4 camera, video, FastRPC and
  subsystem layers for 6.12, and the "Hey Google" fix
- Meddax: the fixes from the taoyao 6.12 kernel
- Momo5418: the DPCM fix and the charger work for sm8350
- Giovanni Ricca, Arian, Cosmin Tanislav, FlowerSea0208, EcrosoftXiao,
  Divyanshu-Modi and Demon000: the 5.4 drivers of vili and sm8350
- Qualcomm, Google, Xiaomi, STMicroelectronics, Goodix, Fingerprint Cards,
  Cirrus Logic, NXP and the Linux developers

The commits taken from others keep their author.

# Building for vili

`build.sh` builds the kernel, the device tree and all the modules. It needs
the tools of Qualcomm's `KERNEL.PLATFORM.5.0`, which are not in this
repository: the Android `common-android16-6.12` kernel manifest has the same
ones. From an Android build environment:

```sh
TOOLS=/path/to/kernel-6.12 vili/build.sh
```

It copies the tools once into `kernel_platform/` (as reflinks where the file
system has them, about 20 GB otherwise), fetches four small Qualcomm
repositories from CodeLinaro, and leaves the result in `out/dist`:

| File | What |
|---|---|
| `Image` | The kernel |
| `lahaina-v2.1.dtb` | The base device tree, for `vendor_boot` |
| `dtbo.img` | vili's overlay |
| `modules/` | The modules, without debug information |
| `modules.load` | The order they load in |

The steps can be run on their own: `vili/build.sh modules dist`.

## Putting it in a ROM

- vili has no `init_boot`, `vendor_dlkm` or `recovery` partition: the modules
  go into the `vendor_boot` ramdisk, in the order of `modules.load`.
- `wlan.ko` is not in `modules.load`. Android loads it from
  `/vendor/lib/modules` once the firmware partitions are mounted.
- The modules in `modules/` that `modules.load` doesn't name are not needed.
- `qcom_edac`, `tz_log_dlkm`, `hdmi_dlkm`, `mac80211` and `adsp_loader_dlkm`
  are left out on purpose: they crash on this phone or repeat what another
  module does.
- Google's signed modules must not be stripped.
- It was tried with `clk_ignore_unused pd_ignore_unused` and
  `mem_sleep_s2idle_only` on the command line. The bootloader cuts the whole
  line at 2048 characters: past some 540 in `vendor_boot` the phone boots to
  recovery.
- The kernel must match its modules. Don't mix builds.

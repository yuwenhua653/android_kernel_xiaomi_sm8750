# Annibale OSS qualification against HyperOS 4.0.6 and AOSP

The normal-boot comparison uses OS4.0.6.0.XPKCNXM. Its vendor_dlkm image has
SHA-256 `2f156bb8b714b142c6751149655bd3de90842c388b9e4d931696964f2752c6a7`.
The paired AOSP load lists come from
[xiaomi-annibale/android_device_xiaomi_annibale-kernel at df318c6](https://github.com/xiaomi-annibale/android_device_xiaomi_annibale-kernel/tree/df318c6b1c81e17d4fdc0fc9333c00c4d90e928a/modules).
Use the build's `source-coverage.json` for actual ELF counts. The companion
modules repository records the original 68 R54 gaps under
`Documentation/xiaomi/annibale-r54-gap-inventory.json`.

## Audio and camera

Annibale LPASS imports the Type-C accessory indicator. The codec creates its
jack when the sound card has `qcom,unsupported-typec-analog-acc`. None of the
eight stock base trees or the board overlay declares that property. The
replacement preserves the property gate, reports the stock jack mask 0x13, and
drains UCSI work before removing the component. The source interface comes from
[MiCode's Annibale audio release](https://github.com/MiCode/vendor_qcom_opensource_audio-kernel/tree/9147f89e4e5814fe172f0f5cd3b774642c27c282/asoc/codecs).

The stock and AOSP `mi_cam` instructions, ABI data and defaults match. The OSS
driver implements five ioctls, a five-second watchdog and per-CPU AMU sampling.
Both WALT callback CRCs and the exported AMU data type are checked with Android
Clang, CFI and BTF. The two ROMs share the camera log interface. HyperOS also
uses Binder and F2FS hooks in `cameramsger` which default to disabled until
userspace enables file tracking. The base camera implementation comes from
[MiCode annibale](https://github.com/MiCode/vendor_qcom_opensource_camera-kernel/tree/90523a7223f3ad562871414cd5997ece2d5a3c60/drivers),
with the missing file tracking interface adapted from
[MiCode darwin](https://github.com/MiCode/vendor_qcom_opensource_camera-kernel/tree/a39db14fef75ca3f08643995f3f1e049cb0d8486/drivers/cam_msger).

## Power and diagnostics

The original DT has one master pump at 0x6e. Its driver can select 0x6f for
the alternate board revision. The source SC path checks complete register
windows, preserves each chip's gate votes and verifies the OVP gate after
writing it. The SY6541 ID is distinguished before any SC programming. Its
specific MCA register backend still requires qualification. Chip detection,
charge negotiation and reverse charging require observations on actual hardware.

The NU1652/1661 and SC96281 firmware images retain their upstream contents.
The NU1665 table has no image. Missing rows and wrong lengths are rejected
before programming. NFG1000 updates require the board opt-in and complete
transactions. Source for the five supplied headers and their individual hashes
are in `drivers/power/supply/mca-oss/ORIGIN.json`.
Building the optional wireless ICs makes their modules available without
adding device nodes to the board.
[Upstream MCA source](https://github.com/xiaomi-onyx-dev/android_kernel_xiaomi_sm8735/tree/09a5a2714470988d6a84f4b3677754af1479b037/drivers/power/supply/mca)

The normal vendor lists on both ROMs select `mca_ut_test`. Its config and
current limit attributes are read-only. The driver chooses `_cn` values on
the China variant and reads the active board properties without a background
worker. The two optional `mem-offline` and `cs_dsp` modules are also built.
The memory-offline DT node is disabled in all eight stock compositions. The
Cirrus helper restores the GPL coefficient loader used by the stock driver.

The thermal interface exposes the same 34 named attributes on the paired ROMs.
OS4 publishes board temperature as MCA event 62 and the AOSP reference uses
event 60. The all-source driver and its MCA consumers use the same enum from
the current tree. The display notifier uses the thermal client slot and the
board's ordered panel list. This interface preserves the HAL's policy inputs.
No new temperature thresholds are assigned.

The OS4 `hardwareinfo.ko` SHA-256 is
`202c76458384eb13dde79c37432ae9e7f91f470c098135388976bab3d9d8c7f5`.
Both ROMs place it in vendor_dlkm and load Qualcomm minidump earlier. It
appends at most 255 bytes per write to the root-only hardware-info attribute
and registers the 4096-byte HARDW_INFO region. The OSS code keeps its backing
allocation resident after registration because the backend may queue the
physical address. Failed registration releases the attribute and buffer.
[Public interface reference](https://github.com/klarnet2009/dada-closed-modules/tree/3c6328d3485aa7a630fe39af99f5a7d3e6e4f58e/ported/hardwareinfo)

Qualification is an offline source build, ELF dependency check and partition
staging test. AOSP and HyperOS boot and hardware behavior need separate
on-device results for the same build.

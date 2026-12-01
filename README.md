# fixgpt

Fixes the GPT header on Exynos Samsung devices. For partitions to be recognised in OSes that are not Linux.

## What does it do

Fixes the GPT header size, going from 512 to 96, and recalculates CRC, then writes the fixed GPT back.

## Usage and examples

```
usage: fixgpt <device>

To return to the stock partition table, reflash the PIT.
```

For devices booted into TWRP:

```
adb push fixgpt /tmp
adb shell "chmod +x /tmp/fixgpt"
adb shell "/tmp/fixgpt /dev/block/sda" # Or /dev/block/mmcblk0 for eMMC devices
```

For devices connected to an X86_64 host via Mass Storage:

```
chmod +x fixgpt-x86_64
sudo ./fixgpt-x86_64 /dev/sdc
```

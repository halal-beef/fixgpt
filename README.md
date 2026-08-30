# fixgpt

Fixes the GPT header on Exynos Samsung devices with UFS. For partitions to be recognised in OSes that are not Linux.

## What does it do

Fixes the out of spec gpt header size, going from 512 to 96, and recalculates CRC, then writes the fixed GPT back.

## Usage and examples

```
usage: fixgpt <device>

To return to the stock partition table, reflash the PIT.
```

```
chmod +x ./fixgpt
./fixgpt /dev/block/sda
```


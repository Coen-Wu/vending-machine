#!/bin/sh
# check_xc8.sh - 用 XC8 編譯 vending_machine.X，確認 PIC 上編譯得過、放得下
#   用法：make -C test xc8
# XC8_CC 是編譯器，XC8_DFP 是 PIC18Fxxxx_DFP 裡的 xc8 資料夾。
# 預設是 macOS 的安裝位置，裝在別的地方就用環境變數指定。
# 只有警告時 XC8 也會回報成功，所以這裡另外檢查：出現預期以外的訊息就算失敗。

: "${XC8_CC:=/Applications/microchip/xc8/v4.00/bin/xc8-cc}"
: "${XC8_DFP:=/Applications/microchip/mplabx/v6.20/packs/Microchip/PIC18Fxxxx_DFP/1.6.159/xc8}"

if [ ! -x "$XC8_CC" ]; then
    echo "XC8 not found: $XC8_CC (set XC8_CC)"
    exit 1
fi
if [ ! -d "$XC8_DFP" ]; then
    echo "Device pack not found: $XC8_DFP (set XC8_DFP)"
    exit 1
fi

# XC8 會在目前的資料夾留下中間檔，所以在 build/xc8 裡編譯
cd "$(dirname "$0")/.." || exit 1
rm -rf build/xc8
mkdir -p build/xc8 && cd build/xc8 || exit 1

# -mreserve 要和 nbproject/configurations.xml 一致
"$XC8_CC" -mcpu=18F4520 -mdfp="$XC8_DFP" -std=c99 -O0 -mwarn=-3 \
    -mreserve=rom@0x7DC0:0x7FFF \
    -o vending_machine.elf ../../vending_machine.X/*.c > xc8.log 2>&1
status=$?
cat xc8.log

if [ $status != 0 ]; then
    echo "XC8 COMPILE FAILED"
    exit 1
fi

# 預期的訊息，說明在 AGENTS.md。用編號和函式名稱比對，行號會變
unexpected=$(grep -E '(error|warning|advisory):' xc8.log |
    grep -vE 'advisory: \(1510\).*"_tmr1_load"' |
    grep -vE 'warning: \(520\) function "_account_(count|name)"')
if [ -n "$unexpected" ]; then
    echo "XC8 UNEXPECTED MESSAGES:"
    printf '%s\n' "$unexpected"
    exit 1
fi
echo "XC8 COMPILE OK"

#!/bin/sh
# check_project.sh - 檢查 MPLAB X 專案有沒有漏掉檔案
#   用法：make -C test check-project
# 比較 vending_machine.X/ 裡的 .c、.h 和 configurations.xml 列出的檔案，
# 兩邊要一樣。測試和 XC8 的檢查指令都不看 configurations.xml，漏了不會發現。

cd "$(dirname "$0")/../vending_machine.X" || exit 1
xml=nbproject/configurations.xml

listed=$(sed -n 's|.*<itemPath>\(.*\.[ch]\)</itemPath>.*|\1|p' "$xml") || exit 1
if [ -z "$listed" ]; then
    echo "No .c or .h files found in $xml"
    exit 1
fi

fail=0
for f in *.c *.h; do
    if ! printf '%s\n' "$listed" | grep -Fqx -- "$f"; then
        echo "$f: not listed in $xml"
        fail=1
    fi
done
for f in $listed; do
    if [ ! -f "$f" ]; then
        echo "$f: listed in $xml but does not exist"
        fail=1
    fi
done

[ $fail = 0 ] && echo "MPLAB X project file list OK"
exit $fail

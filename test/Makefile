# 在電腦上執行的單元測試和檢查（只有 xc8 需要安裝 XC8，都不需要板子）
#   make -C test                 全部測試
#   make -C test test_button     只跑一支
#   make -C test sanitize        全部測試，並檢查陣列越界和未定義行為
#   make -C test check-project   檢查 MPLAB X 專案有沒有漏掉檔案
#   make -C test xc8             用 XC8 編譯韌體
# EXTRA_CFLAGS 可以加編譯選項，例如 CI 用 -Werror 把警告當成錯誤。
# 只改選項不會重新編譯，所以在自己電腦上要加 -B：
#   make -B -C test EXTRA_CFLAGS=-Werror
# 測試框架是 Unity v2.7.0（unity/，從官方原封不動複製，不要修改）。
# 新增 test_xxx.c 時，在 TESTS 加上名稱，並用 SRC_test_xxx 列出要一起編譯的韌體檔案。

FW  := ../vending_machine.X
OUT := ../build/test

TESTS := test_account test_bt test_button test_lcd test_machine test_sensor test_servo test_timer0

SRC_test_account := account.c
SRC_test_bt      := bt.c account.c
SRC_test_button  := button.c timer0.c
SRC_test_lcd     := lcd.c
SRC_test_machine := machine.c button.c sensor.c servo.c timer0.c
SRC_test_sensor  := sensor.c timer0.c
SRC_test_servo   := servo.c timer0.c
SRC_test_timer0  := timer0.c

EXTRA_CFLAGS :=
CFLAGS := -std=c99 -Wall -Wextra -g -Ifake -Iunity -I. -I$(FW) $(EXTRA_CFLAGS)
SANITIZE := -fsanitize=address,undefined -fno-sanitize-recover=all

.PHONY: all sanitize check-project xc8 $(TESTS)

# 某支測試失敗時仍跑完其他的，最後才回報失敗
all:
	@fail=0; for t in $(TESTS); do $(MAKE) --no-print-directory $$t || fail=1; done; \
	if [ $$fail = 0 ]; then echo "ALL PASSED"; else echo "SOME TESTS FAILED"; exit 1; fi

# 放在另一個資料夾，才不會拿到沒加檢查的舊執行檔
sanitize:
	@$(MAKE) --no-print-directory all OUT=$(OUT)-sanitize EXTRA_CFLAGS="$(SANITIZE) $(EXTRA_CFLAGS)"

check-project:
	@sh check_project.sh

xc8:
	@sh check_xc8.sh

$(TESTS): %: $(OUT)/%
	@echo "== $@"
	@$(OUT)/$@

# 任何標頭檔改了就重新編譯，檔案很少，不用細分相依
.SECONDEXPANSION:
$(OUT)/%: %.c $$(addprefix $(FW)/,$$(SRC_$$*)) fake/fake_regs.c unity/unity.c $(wildcard $(FW)/*.h *.h fake/*.h unity/*.h) Makefile
	@mkdir -p $(OUT)
	@$(CC) $(CFLAGS) -o $@ $(filter %.c,$^)

# SPDX-License-Identifier: Apache-2.0
#
#   make test        host unit tests (gcc, ASan + UBSan)
#   make test-tsan   ring buffer thread test under ThreadSanitizer
#   make firmware    cross-build release and diag ELFs (arm-none-eabi-gcc)
#   make size        firmware + section sizes
#   make cppcheck    static analysis of all firmware sources
#   make tidy        clang-tidy on the hardware-independent modules

BUILD      ?= build
HOST_CC    ?= gcc
CROSS      ?= arm-none-eabi-
CLANG_TIDY ?= clang-tidy

LOGIC_SRC := src/lib/crc8.c src/lib/ringbuf.c src/lib/serial_rx.c \
             src/app/console.c src/app/frame.c src/app/touch.c src/app/sht4x.c \
             src/app/sensor.c src/app/report.c
DRV_SRC   := src/drivers/board.c src/drivers/gpio.c src/drivers/uart.c \
             src/drivers/i2c.c src/drivers/adc.c src/drivers/startup.c
FW_SRC    := $(LOGIC_SRC) src/app/main.c $(DRV_SRC)
TEST_SRC  := $(wildcard tests/host/*.c)

INC       := -Isrc/lib -Isrc/app -Isrc/drivers
CMSIS_INC := -isystem third_party/cmsis/core -isystem third_party/cmsis/device_f4
WARN      := -Wall -Wextra -Werror -Wshadow -Wconversion -Wstrict-prototypes -Wmissing-prototypes

# ---- host unit tests ----
HOST_CFLAGS := -std=c11 -DDIAG_COMMANDS -g -O1 $(WARN) -Wno-missing-prototypes -fno-omit-frame-pointer -pthread $(INC)
SAN         := -fsanitize=address,undefined -fno-sanitize-recover=all

.PHONY: all test test-tsan firmware size cppcheck tidy clean
all: test firmware

$(BUILD)/host/unit_tests: $(LOGIC_SRC) $(TEST_SRC) $(wildcard src/*/*.h tests/host/*.h)
	@mkdir -p $(@D)
	$(HOST_CC) $(HOST_CFLAGS) $(SAN) $(LOGIC_SRC) $(TEST_SRC) -o $@

$(BUILD)/host/unit_tests_tsan: $(LOGIC_SRC) $(TEST_SRC) $(wildcard src/*/*.h tests/host/*.h)
	@mkdir -p $(@D)
	$(HOST_CC) $(HOST_CFLAGS) -fsanitize=thread $(LOGIC_SRC) $(TEST_SRC) -o $@

test: $(BUILD)/host/unit_tests
	$<

# setarch -R: TSan cannot map its shadow memory with the high ASLR entropy of recent kernels.
test-tsan: $(BUILD)/host/unit_tests_tsan
	setarch $$(uname -m) -R $<

# ---- firmware ----
# Two builds of the same sources: release, and diag with the stall/fault
# test commands (-DDIAG_COMMANDS). The Renode tests run the diag build.
FW_ELF    := $(BUILD)/fw/sensor-node.elf
DIAG_ELF  := $(BUILD)/fw-diag/sensor-node.elf
FW_FLAGS  := -mcpu=cortex-m4 -mthumb -mfloat-abi=soft
FW_CFLAGS := -std=c11 -Os -g3 $(FW_FLAGS) $(WARN) -ffunction-sections -fdata-sections \
             -DSTM32F407xx $(INC) $(CMSIS_INC)
FW_LDFLAGS := $(FW_FLAGS) -T src/drivers/stm32f407vg.ld -nostartfiles --specs=nano.specs \
              --specs=nosys.specs -Wl,--gc-sections -Wl,--fatal-warnings
FW_OBJ    := $(patsubst %.c,$(BUILD)/fw/%.o,$(FW_SRC))
DIAG_OBJ  := $(patsubst %.c,$(BUILD)/fw-diag/%.o,$(FW_SRC))

$(BUILD)/fw/%.o: %.c
	@mkdir -p $(@D)
	$(CROSS)gcc $(FW_CFLAGS) -MMD -MP -c $< -o $@

$(BUILD)/fw-diag/%.o: %.c
	@mkdir -p $(@D)
	$(CROSS)gcc $(FW_CFLAGS) -DDIAG_COMMANDS -MMD -MP -c $< -o $@

%/sensor-node.elf: src/drivers/stm32f407vg.ld
	$(CROSS)gcc $(filter %.o,$^) $(FW_LDFLAGS) -Wl,-Map=$*/sensor-node.map -o $@

$(FW_ELF): $(FW_OBJ)
$(DIAG_ELF): $(DIAG_OBJ)

firmware: $(FW_ELF) $(DIAG_ELF)

size: $(FW_ELF) $(DIAG_ELF)
	@for elf in $^; do echo "== $$elf"; $(CROSS)size -A -d $$elf | grep -E '^(section|\.isr_vector|\.text|\.ARM\.exidx|\.data|\.bss|\.noinit)'; $(CROSS)size -B -d $$elf | tail -n1; done

-include $(FW_OBJ:.o=.d) $(DIAG_OBJ:.o=.d)

# ---- static analysis ----
cppcheck:
	cppcheck --std=c11 --enable=warning,style,performance,portability \
	  --error-exitcode=1 --inline-suppr --suppressions-list=.cppcheck-suppressions \
	  -DSTM32F407xx -DDIAG_COMMANDS -D__GNUC__ -D__ARM_ARCH_7EM__ $(INC) \
	  -Ithird_party/cmsis/core -Ithird_party/cmsis/device_f4 $(FW_SRC)

tidy:
	$(CLANG_TIDY) --quiet $(LOGIC_SRC) -- -std=c11 -DDIAG_COMMANDS $(INC)

clean:
	rm -rf $(BUILD)

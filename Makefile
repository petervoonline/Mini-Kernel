# Build, run and test the kernel.
#
#   make            build build/kernel.bin
#   make run        boot it in QEMU (serial output in this terminal)
#   make test       boot headless, exit with the kernel's test result
#   make debug      boot paused, waiting for gdb on :1234
#   make VERBOSE=1  also log page faults, allocations, file operations

PLATFORM := $(shell uname)
ifeq ($(PLATFORM),Darwin)
CROSS ?= x86_64-elf-
else
CROSS ?= x86_64-linux-gnu-
endif

CXX   := $(CROSS)gcc
LD    := $(CROSS)ld
AS    := nasm
QEMU  ?= qemu-system-i386

BUILD := build
SRC_DIRS := src src/arch src/lib src/mm src/sched src/drivers src/fs

CXXFLAGS := -m32 -ffreestanding -nostdlib -fno-builtin -nostartfiles -nodefaultlibs \
            -fno-exceptions -fno-rtti -fno-stack-protector -fno-threadsafe-statics \
            -fleading-underscore -fno-asynchronous-unwind-tables -fno-pie \
            -Wall -MMD -MP $(addprefix -I,$(SRC_DIRS))
ifeq ($(VERBOSE),1)
CXXFLAGS += -DKERNEL_VERBOSE
endif

C_SRCS   := $(foreach d,$(SRC_DIRS),$(wildcard $(d)/*.C))
ASM_SRCS := src/arch/machine_low.asm src/arch/paging_low.asm src/sched/threads_low.asm

# start.o goes first so the multiboot header lands at the front of the image
START_OBJ := $(BUILD)/src/boot/start.o
OBJS := $(START_OBJ) $(C_SRCS:%.C=$(BUILD)/%.o) $(ASM_SRCS:%.asm=$(BUILD)/%.o)

KERNEL := $(BUILD)/kernel.bin
DISK   := $(BUILD)/c.img
DISK_MB := 10

QEMU_FLAGS := -kernel $(KERNEL) -serial stdio -m 32M \
              -device piix3-ide,id=ide \
              -drive id=disk,file=$(DISK),format=raw,if=none \
              -device ide-hd,drive=disk,bus=ide.0 \
              -device isa-debug-exit,iobase=0xf4,iosize=0x04

# Machine::shutdown(true) writes 0x10 to port 0xf4; QEMU exits with (0x10 << 1) | 1
TEST_PASS_CODE := 33
TEST_TIMEOUT   := 120

.PHONY: all run test debug clean

all: $(KERNEL)

$(KERNEL): $(OBJS) linker.ld
	$(LD) -melf_i386 -T linker.ld -o $@ $(OBJS)

$(BUILD)/%.o: %.C
	@mkdir -p $(@D)
	$(CXX) $(CXXFLAGS) -c -o $@ $<

$(START_OBJ): src/boot/start.asm src/boot/gdt_low.asm src/boot/idt_low.asm src/boot/irq_low.asm
	@mkdir -p $(@D)
	$(AS) -f elf -i src/boot/ -o $@ $<

$(BUILD)/%.o: %.asm
	@mkdir -p $(@D)
	$(AS) -f elf -o $@ $<

$(DISK):
	@mkdir -p $(@D)
	truncate -s $(DISK_MB)M $@

run: $(KERNEL) $(DISK)
	$(QEMU) $(QEMU_FLAGS)

test: $(KERNEL) $(DISK)
	@timeout $(TEST_TIMEOUT) $(QEMU) $(QEMU_FLAGS) -display none; \
	code=$$?; \
	if [ $$code -eq $(TEST_PASS_CODE) ]; then echo "== kernel tests passed"; \
	elif [ $$code -eq 124 ]; then echo "== kernel timed out"; exit 1; \
	else echo "== kernel tests failed (qemu exit $$code)"; exit 1; fi

debug: $(KERNEL) $(DISK)
	$(QEMU) $(QEMU_FLAGS) -s -S

clean:
	rm -rf $(BUILD)

-include $(OBJS:.o=.d)

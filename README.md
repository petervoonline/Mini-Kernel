# mini-kernel

A small 32-bit x86 kernel written in freestanding C++. It boots under QEMU and has:

- **Physical memory**: contiguous frame allocator with separate kernel and process pools
- **Paging**: two-level page tables with demand paging and a recursively mapped page directory
- **Virtual memory pools**: region allocator on top of paging, also used for the kernel heap (`new` / `delete`)
- **Kernel threads**: context switching and a FIFO scheduler that cleans up finished threads
- **Disk**: ATA PIO driver that yields the CPU while the device is busy
- **File system**: inode table and free-block bitmap on disk, with sequential file reads and writes

At boot it runs self tests as concurrent threads sharing the disk and heap, then exits QEMU with a pass or fail code, so `make test` works in CI.

## Build and run

You need `nasm`, a cross gcc/ld for x86 (`x86_64-linux-gnu-gcc` on Linux, `x86_64-elf-gcc` on macOS) and `qemu-system-i386`.

```sh
make            # build/kernel.bin
make run        # boot in QEMU, serial output in the terminal
make test       # boot headless, exit 0 if every check passes
make debug      # boot paused, attach gdb to localhost:1234
make VERBOSE=1  # also log page faults, allocations and file operations
```

The 10 MB disk image (`build/c.img`) is created on first run.

A successful run ends with:

```
== 791 checks passed, 0 failed
ALL TESTS PASSED
```

## Layout

```
src/
  kernel.C        boot sequence and self tests
  system.H        memory layout and global components
  boot/           multiboot entry, GDT/IDT/IRQ stubs
  arch/           CPU setup, exceptions, interrupts, port I/O, CR registers
  lib/            console (VGA + serial), utilities, assert, debug logging
  mm/             frame pools, page table, VM pools
  sched/          threads, context switch, scheduler
  drivers/        PIT timer, ATA disk, non-blocking disk
  fs/             file system and files
```

## Memory layout

| Physical range | Use |
|---|---|
| 0 to 1 MB | BIOS, VGA memory |
| 1 to 2 MB | kernel image, boot stack |
| 2 to 4 MB | kernel frame pool, identity mapped (thread stacks) |
| 4 to 32 MB | process frame pool (page tables, VM pool pages) |
| 15 to 16 MB | hole, marked inaccessible |

| Virtual range | Use |
|---|---|
| 0 to 4 MB | identity mapped and shared |
| 512 MB to 768 MB | code pool (test pool) |
| 1 GB to 1.25 GB | kernel heap |
| top 4 MB | recursive page table mapping |

## Design notes

**Thread stacks are never demand paged.** A push to a missing stack page would fault, and pushing the fault frame onto that same page would double fault. Stacks therefore come from the identity mapped kernel frame pool.

**The disk is shared safely.** A thread owns the controller for a whole block transfer, so commands never interleave. While the device is busy it waits in a blocked queue, which the scheduler checks on each yield. If no other thread can run, it polls instead.

**The page fault handler only handles missing pages.** Protection faults, and faults outside every registered VM pool, stop the kernel.

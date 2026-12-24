# mini-kernel

A small 32-bit x86 kernel written in freestanding C++. It boots under QEMU and has:

- **Physical memory**: contiguous frame allocator, 2 bits per frame, with separate kernel and process pools
- **Paging**: two-level page tables with demand paging. The page directory maps itself (recursive mapping), so page tables can live anywhere in physical memory.
- **Virtual memory pools**: region allocator on top of paging. The kernel heap (`new` / `delete`) is one of them.
- **Kernel threads**: context switching and a FIFO scheduler that cleans up finished threads
- **Disk**: ATA PIO driver whose waiting threads give up the CPU while the device is busy
- **File system**: inode table and free-block bitmap on disk, with sequential file reads and writes

At boot the kernel runs a self-test suite. The tests run as concurrent threads that share the disk and the heap. When they finish, the kernel prints a summary and exits QEMU with a pass or fail code, so `make test` works in CI.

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

Expected output:

```
[PASS] page table demand paging
Kernel is up. Starting test threads.

ticker: burst 0
...
[PASS] scheduler round trip (ticker)
[PASS] vm pools (code pool + kernel heap via new/delete)
[PASS] file system (30 iterations + remount)
[PASS] non-blocking disk raw block I/O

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

**Thread stacks are never demand paged.** If a stack page were missing, the push that touches it would fault, and the CPU would then try to push the fault frame onto that same missing page. That is a double fault. Stacks therefore come from the identity mapped kernel frame pool and go back to it when the thread is deleted.

**The disk is shared safely.** A thread that has issued an ATA command owns the controller until its 512 bytes have moved, so another thread cannot slip a command in between. While the device is busy, the thread waits in a blocked queue. The scheduler moves it back to the ready queue on the next context switch after the disk is ready. If no other thread can run, it polls instead.

**The page fault handler only handles missing pages.** A protection fault on a page that is already mapped stops the kernel instead of replacing that page with a fresh frame. A fault outside every registered VM pool also stops it.

## Possible next steps

- Round-robin preemption driven by the timer interrupt
- Waking disk waiters from the IDE interrupt instead of polling on each yield
- A small-object allocator on the heap (each `new` currently takes at least one page)
- Multi-block files and a larger free-block bitmap
- Coalescing adjacent free regions in the VM pool

## Credits

The base framework is by R. Bettati: boot code, descriptor tables, console, the ATA driver, class interfaces and the original test drivers. The low-level thread switch is derived from David Hovemeyer's GeekOS. Files keep their original author headers.
